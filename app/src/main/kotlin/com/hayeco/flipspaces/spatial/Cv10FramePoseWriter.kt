package com.hayeco.flipspaces.spatial

import android.os.IBinder
import android.os.Parcel
import android.os.ParcelFileDescriptor
import android.system.ErrnoException
import android.system.Os
import android.system.OsConstants
import android.util.Log
import com.hayeco.flipspaces.core.spatial.Quat
import java.io.Closeable
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Sends the orientation actually represented by a direct CV10 output buffer. */
internal class Cv10FramePoseWriter private constructor(private val descriptor: ParcelFileDescriptor) : Closeable {
    private val record = ByteBuffer.allocate(RECORD_BYTES).order(ByteOrder.LITTLE_ENDIAN)
    private var lastStamp = 0L
    private var usable = true

    fun publish(stamp: Long, predictedAt: Long, recenter: Int, center: Quat, top: Quat, bottom: Quat) {
        if (!usable || stamp <= lastStamp) return
        lastStamp = stamp
        record.clear()
        record.putInt(MAGIC).putInt(recenter).putLong(stamp).putLong(predictedAt)
        putOrientation(center)
        putOrientation(top)
        putOrientation(bottom)
        try {
            Os.write(descriptor.fileDescriptor, record.array(), 0, RECORD_BYTES)
        } catch (error: ErrnoException) {
            // Rendering must continue if the consumer lags, skips a buffer or has already exited.
            if (error.errno != OsConstants.EAGAIN) {
                usable = false
                Log.w(TAG, "CV10 frame pose channel closed", error)
            }
        } catch (error: IOException) {
            usable = false
            Log.w(TAG, "CV10 frame pose channel closed", error)
        }
    }

    private fun putOrientation(orientation: Quat) {
        record.putFloat(orientation.x).putFloat(orientation.y).putFloat(orientation.z).putFloat(orientation.w)
    }

    override fun close() {
        runCatching { descriptor.close() }
            .onFailure { Log.w(TAG, "Could not close CV10 frame pose channel", it) }
    }

    companion object {
        const val EXTRA = "org.cv10.pocketxr.extra.FRAME_POSE_SOURCE"
        private const val TAG = "PocketXR-CV10"
        private const val DESCRIPTOR = "org.cv10.pocketxr.frame_pose_source.v1"
        private const val MAGIC = 0x31505643 // CVP1
        private const val RECORD_BYTES = 72

        fun open(source: IBinder): Cv10FramePoseWriter? {
            val request = Parcel.obtain()
            val reply = Parcel.obtain()
            return try {
                request.writeInterfaceToken(DESCRIPTOR)
                if (!source.transact(IBinder.FIRST_CALL_TRANSACTION, request, reply, 0)) return null
                reply.readException()
                reply.readTypedObject(ParcelFileDescriptor.CREATOR)?.let(::Cv10FramePoseWriter)
            } catch (error: Exception) {
                Log.w(TAG, "CV10 frame pose channel unavailable", error)
                null
            } finally {
                request.recycle()
                reply.recycle()
            }
        }
    }
}
