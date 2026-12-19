// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import java.io.Closeable
import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder.LITTLE_ENDIAN
import kotlin.math.abs

data class Performance(val file: File, val rate: Int, val frames: Long) {
    val seconds get() = (frames / rate).toInt()
}

data class StereoLevels(val seconds: Int, val rate: Int, val left: Float, val right: Float)

/** Stream interleaved stereo PCM16 to disk. Only the current block lives in RAM. */
class StereoWave(private val file: File, val rate: Int) : Closeable {
    private val output: RandomAccessFile
    private val block = ByteBuffer.allocate(16384).order(LITTLE_ENDIAN)
    var frames = 0L
        private set

    init {
        require(rate == 44100 || rate == 48000)
        check(file.createNewFile()) { "Recording already exists." }
        output = RandomAccessFile(file, "rw")
        try {
            output.write(header(rate, 0))
        } catch (e: Exception) {
            output.close()
            file.delete()
            throw e
        }
    }

    fun append(samples: ShortArray, count: Int): StereoLevels {
        require(count in 2..minOf(samples.size, block.capacity() / 2) && count % 2 == 0)
        check((frames + count / 2) * 4 <= MAX_DATA) { "WAV size limit reached." }
        var left = 0
        var right = 0
        block.clear()
        for (i in 0 until count step 2) {
            left = maxOf(left, abs(samples[i].toInt()))
            right = maxOf(right, abs(samples[i + 1].toInt()))
            block.putShort(samples[i]).putShort(samples[i + 1])
        }
        output.write(block.array(), 0, count * 2)
        frames += count / 2
        return StereoLevels((frames / rate).toInt(), rate, left / 32768f, right / 32768f)
    }

    override fun close() {
        output.use {
            it.setLength(44 + frames * 4)
            it.seek(0)
            it.write(header(rate, frames * 4))
        }
        if (frames == 0L) file.delete()
    }

    companion object {
        private const val MAX_DATA = 0xffffffffL - 36

        private fun header(rate: Int, length: Long): ByteArray = ByteBuffer.allocate(44).order(LITTLE_ENDIAN)
            .put("RIFF".toByteArray()).putInt((36 + length).toInt()).put("WAVEfmt ".toByteArray())
            .putInt(16).putShort(1).putShort(2).putInt(rate).putInt(rate * 4)
            .putShort(4).putShort(16).put("data".toByteArray()).putInt(length.toInt()).array()

        /** Only called on our private recordings. Finish a pending header after process death. */
        fun inspect(file: File): Performance? = RandomAccessFile(file, "rw").use { input ->
            val length = input.length() - 44
            if (length !in 4..MAX_DATA) return null
            val bytes = ByteArray(44)
            input.readFully(bytes)
            val rate = ByteBuffer.wrap(bytes).order(LITTLE_ENDIAN).getInt(24)
            if (rate != 44100 && rate != 48000) return null
            val frames = length / 4
            val complete = header(rate, frames * 4)
            if (!bytes.contentEquals(complete)) {
                if (!bytes.contentEquals(header(rate, 0))) return null
                input.setLength(44 + frames * 4)
                input.seek(0)
                input.write(complete)
            }
            Performance(file, rate, frames)
        }
    }
}
