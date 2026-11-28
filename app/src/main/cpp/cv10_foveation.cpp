#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <jni.h>
#include <sys/system_properties.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

// GL_EXT_fragment_shading_rate tokens are absent from the NDK 27 headers.
constexpr GLenum rate1x1 = 0x96A6;
constexpr GLenum rate2x2 = 0x96A9;
constexpr GLenum rateAttachment = 0x96D1;
constexpr GLenum keepRate = 0x96D2;
constexpr GLenum replaceRate = 0x96D3;
constexpr GLenum minTileWidth = 0x96D7;
constexpr GLenum maxTileWidth = 0x96D8;
constexpr GLenum minTileHeight = 0x96D9;
constexpr GLenum maxTileHeight = 0x96DA;
constexpr uint8_t encoded2x2 = 5; // log2(width) in bits 2–3, log2(height) in bits 0–1.
constexpr char tag[] = "PocketXR-CV10";

using GetRates = void (*)(GLsizei, GLsizei, GLsizei*, GLenum*);
using SetRate = void (*)(GLenum);
using AttachRate = void (*)(GLenum, GLenum, GLuint, GLint, GLsizei, GLsizei, GLsizei);
using CombineRates = void (*)(GLenum, GLenum);

CombineRates combineRates() {
    static const auto entry = reinterpret_cast<CombineRates>(eglGetProcAddress("glShadingRateCombinerOpsEXT"));
    return entry;
}

SetRate drawRate() {
    static const auto entry = reinterpret_cast<SetRate>(eglGetProcAddress("glShadingRateEXT"));
    return entry;
}

bool supportsExtension(const char* extension) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto* name = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, i));
        if (name && std::strcmp(name, extension) == 0) return true;
    }
    return false;
}

bool supportsCoarseRate(GLsizei samples) {
    const auto getRates = reinterpret_cast<GetRates>(eglGetProcAddress("glGetFragmentShadingRatesEXT"));
    if (!getRates) return false;
    std::array<GLenum, 9> rates{};
    GLsizei count = 0;
    getRates(samples, rates.size(), &count, rates.data());
    return std::find(rates.begin(), rates.end(), rate2x2) != rates.end();
}

jint uniformFallback(const char* reason) {
    __android_log_print(ANDROID_LOG_INFO, tag, "CV10 GLES FFR inactive: %s", reason);
    return 0;
}

} // namespace

extern "C" JNIEXPORT jint JNICALL
Java_com_hayeco_flipspaces_spatial_Cv10Optics_readPoseOffsetMs(JNIEnv*, jobject) {
    char setting[PROP_VALUE_MAX]{};
    if (__system_property_get("debug.pocketxr.cv10_pose_offset_ms", setting) <= 0) return 0;
    char* end = nullptr;
    const long value = std::strtol(setting, &end, 10);
    return end != setting && *end == '\0' && value >= -45 && value <= 45 ? static_cast<jint>(value) : 0;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_hayeco_flipspaces_spatial_Cv10Optics_readPoseTrace(JNIEnv*, jobject) {
    char setting[PROP_VALUE_MAX]{};
    return __system_property_get("debug.pocketxr.cv10_pose_trace", setting) > 0 &&
        std::strcmp(setting, "1") == 0 ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_hayeco_flipspaces_spatial_Cv10Optics_readMonadoScanoutPose(JNIEnv*, jobject) {
    char setting[PROP_VALUE_MAX]{};
    const bool projection = __system_property_get("debug.cv10.pocket_atw", setting) > 0 &&
        std::strcmp(setting, "1") == 0;
    return projection && __system_property_get("debug.xrt.CV10_SCANOUT_FEEDBACK", setting) > 0 &&
        std::strcmp(setting, "true") == 0 ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_hayeco_flipspaces_spatial_Cv10Optics_initQuadFoveation(JNIEnv*, jobject) {
    char setting[PROP_VALUE_MAX]{};
    if (__system_property_get("debug.pocketxr.cv10_quad_ffr", setting) <= 0 || std::strcmp(setting, "1") != 0) {
        return JNI_FALSE;
    }
    if (!supportsExtension("GL_EXT_fragment_shading_rate") || !drawRate()) {
        return uniformFallback("draw-call shading rate unavailable");
    }
    GLint samples = 0;
    glGetIntegerv(GL_SAMPLES, &samples);
    if (!supportsCoarseRate(std::max(1, samples))) {
        return uniformFallback("2x2 shading unsupported for the direct surface");
    }
    drawRate()(rate2x2);
    const GLenum error = glGetError();
    drawRate()(rate1x1);
    if (error != GL_NO_ERROR) return uniformFallback("direct framebuffer rejected 2x2 shading");
    __android_log_print(ANDROID_LOG_INFO, tag, "CV10 quad GLES FFR active: 2x2 context, 1x1 inset");
    return JNI_TRUE;
}

extern "C" JNIEXPORT void JNICALL
Java_com_hayeco_flipspaces_spatial_Cv10Optics_setQuadContextRate(JNIEnv*, jobject, jboolean coarse) {
    drawRate()(coarse ? rate2x2 : rate1x1);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_hayeco_flipspaces_spatial_Cv10Foveation_create(JNIEnv*, jobject, jint width, jint height,
                                                       jint firstFbo, jint secondFbo) {
    char setting[PROP_VALUE_MAX]{};
    if (__system_property_get("debug.pocketxr.cv10_ffr", setting) > 0 && std::strcmp(setting, "0") == 0) {
        return uniformFallback("disabled by debug.pocketxr.cv10_ffr");
    }
    if (!supportsExtension("GL_EXT_fragment_shading_rate_attachment")) {
        return uniformFallback("GL_EXT_fragment_shading_rate_attachment unavailable");
    }
    const auto attach = reinterpret_cast<AttachRate>(eglGetProcAddress("glFramebufferShadingRateEXT"));
    if (!attach || !combineRates()) return uniformFallback("missing GLES entry points");
    if (!supportsCoarseRate(1)) return uniformFallback("2x2 shading unsupported");
    GLint minWidth = 0, minHeight = 0, maxWidth = 0, maxHeight = 0;
    glGetIntegerv(minTileWidth, &minWidth);
    glGetIntegerv(minTileHeight, &minHeight);
    glGetIntegerv(maxTileWidth, &maxWidth);
    glGetIntegerv(maxTileHeight, &maxHeight);
    const int tile = std::max(minWidth, minHeight);
    if (tile <= 0 || tile > std::min(maxWidth, maxHeight)) {
        return uniformFallback("no supported square shading-rate texel size");
    }

    const int cols = (width + tile - 1) / tile;
    const int rows = (height + tile - 1) / tile;
    std::vector<uint8_t> density(static_cast<size_t>(cols) * rows, encoded2x2);
    const int eyeWidth = width / 2;
    // The center 52% of each axis includes the 40% optical inset and a late-warp margin.
    for (int eye = 0; eye < 2; ++eye) {
        const int firstCol = (eye * eyeWidth + eyeWidth * 24 / 100) / tile;
        const int lastCol = (eye * eyeWidth + eyeWidth * 76 / 100 + tile - 1) / tile;
        const int firstRow = (height * 24 / 100) / tile;
        const int lastRow = (height * 76 / 100 + tile - 1) / tile;
        for (int row = firstRow; row < lastRow; ++row) {
            const auto start = density.begin() + static_cast<size_t>(row) * cols;
            std::fill(start + firstCol, start + lastCol, 0);
        }
    }

    GLint previousTexture = 0, previousFbo = 0, unpackAlignment = 0, unpackBuffer = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousFbo);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpackAlignment);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpackBuffer);
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R8UI, cols, rows);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RED_INTEGER, GL_UNSIGNED_BYTE, density.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, unpackAlignment);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpackBuffer);
    glBindTexture(GL_TEXTURE_2D, previousTexture);

    const std::array<GLuint, 2> buffers{static_cast<GLuint>(firstFbo), static_cast<GLuint>(secondFbo)};
    GLenum error = glGetError();
    GLenum status = GL_FRAMEBUFFER_COMPLETE;
    for (const auto buffer : buffers) {
        if (error != GL_NO_ERROR || status != GL_FRAMEBUFFER_COMPLETE) break;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, buffer);
        attach(GL_DRAW_FRAMEBUFFER, rateAttachment, texture, 0, 1, tile, tile);
        status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
        error = glGetError();
    }
    if (error != GL_NO_ERROR || status != GL_FRAMEBUFFER_COMPLETE) {
        for (const auto buffer : buffers) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, buffer);
            attach(GL_DRAW_FRAMEBUFFER, rateAttachment, 0, 0, 1, tile, tile);
        }
        glDeleteTextures(1, &texture);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, previousFbo);
        __android_log_print(ANDROID_LOG_WARN, tag, "CV10 GLES FFR framebuffer rejected: GL 0x%x, FBO 0x%x", error, status);
        return 0;
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, previousFbo);
    __android_log_print(ANDROID_LOG_INFO, tag, "CV10 GLES FFR active: 1x1 center, 2x2 periphery, %dx%d SBS, %dpx tiles",
                        width, height, tile);
    return static_cast<jint>(texture);
}

extern "C" JNIEXPORT void JNICALL
Java_com_hayeco_flipspaces_spatial_Cv10Foveation_useAttachment(JNIEnv*, jobject, jboolean enabled) {
    combineRates()(keepRate, enabled ? replaceRate : keepRate);
}
