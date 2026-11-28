package com.hayeco.flipspaces.spatial

import androidx.annotation.Keep
import com.hayeco.flipspaces.core.spatial.GlassesOptics
import kotlin.math.atan
import kotlin.math.sqrt
import kotlin.math.tan

/** The square per-eye projection consumed by Monado CV10's optical preview. */
@Keep
internal object Cv10Optics {
    const val DISPLAY_NAME = "Monado CV10 Pocket XR Optics"
    const val CONTEXT_EYE_SIZE = 1600
    const val FOCUS_TANGENT_SCALE = 0.4f
    private const val HALF_FOV_DEG = 47.5

    private val diagonalFov = Math.toDegrees(2 * atan(sqrt(2.0) * tan(Math.toRadians(HALF_FOV_DEG))))
    val optics = GlassesOptics(CONTEXT_EYE_SIZE, CONTEXT_EYE_SIZE, diagonalFov.toFloat())

    fun poseOffsetNs() = readIfAvailable(0, ::readPoseOffsetMs) * 1_000_000L
    fun poseTrace() = readIfAvailable(false, ::readPoseTrace)
    fun monadoScanoutPose() = readIfAvailable(false, ::readMonadoScanoutPose)
    fun quadFoveation() = readIfAvailable(false, ::initQuadFoveation)
    external fun setQuadContextRate(coarse: Boolean)

    private fun <T> readIfAvailable(default: T, read: () -> T): T = runCatching {
        System.loadLibrary("flipspaces_frametimes")
        read()
    }.getOrDefault(default)

    private external fun readPoseOffsetMs(): Int
    private external fun readPoseTrace(): Boolean
    private external fun readMonadoScanoutPose(): Boolean
    private external fun initQuadFoveation(): Boolean
}
