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
    private const val EYE_SIZE = 1600
    private const val HALF_FOV_DEG = 47.5

    private val diagonalFov = Math.toDegrees(2 * atan(sqrt(2.0) * tan(Math.toRadians(HALF_FOV_DEG))))
    val optics = GlassesOptics(EYE_SIZE, EYE_SIZE, diagonalFov.toFloat())

    fun poseOffsetNs() = readIfAvailable(0, ::readPoseOffsetMs) * 1_000_000L
    fun poseTrace() = readIfAvailable(false, ::readPoseTrace)
    fun monadoScanoutPose() = readIfAvailable(false, ::readMonadoScanoutPose)

    private fun <T> readIfAvailable(default: T, read: () -> T): T = runCatching {
        System.loadLibrary("flipspaces_frametimes")
        read()
    }.getOrDefault(default)

    private external fun readPoseOffsetMs(): Int
    private external fun readPoseTrace(): Boolean
    private external fun readMonadoScanoutPose(): Boolean
}
