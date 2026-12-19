// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import java.nio.ByteBuffer
import java.nio.ByteOrder.LITTLE_ENDIAN
import kotlin.math.*

const val RATE = 11025
const val MAX_SAMPLES = 8 * RATE

/** OXT2 takes exactly twice as long per sample. Never round 5512.5 to a device rate. */
class Tape(val pcm: ShortArray, val lp: Boolean) {
    init {
        require(pcm.size in RATE..MAX_SAMPLES) { "Invalid OXIDE tape length." }
    }

    val seconds = pcm.size * (if (lp) 2f else 1f) / RATE
    fun bytes(): ByteArray {
        val out = ByteBuffer.allocate(4 + pcm.size * 2).order(LITTLE_ENDIAN)
        out.put(if (lp) "OXT2".toByteArray() else "OXT1".toByteArray())
        out.asShortBuffer().put(pcm)
        return out.array()
    }

    companion object {
        fun read(data: ByteArray): Tape {
            require(data.size in 4 + 2 * RATE..4 + 2 * MAX_SAMPLES && data.size % 2 == 0) {
                "Invalid OXIDE tape length."
            }
            val tag = String(data, 0, 4, Charsets.US_ASCII)
            require(tag == "OXT1" || tag == "OXT2") { "Expected OXT1 or OXT2 audio." }
            val pcm = ShortArray((data.size - 4) / 2)
            ByteBuffer.wrap(data, 4, pcm.size * 2).order(LITTLE_ENDIAN).asShortBuffer().get(pcm)
            return Tape(pcm, tag == "OXT2")
        }

        fun cut(mono: ShortArray, rate: Int, durationMs: Int): Tape {
            require(rate in 8000..192000 && durationMs in 1000..16000)
            val normal = min((durationMs * RATE / 1000.0).roundToInt(),
                (mono.size.toDouble() * RATE / rate).roundToInt())
            require(normal >= RATE) { "Choose at least one second of audio." }
            val lp = normal > MAX_SAMPLES
            val count = if (lp) (normal + 1) / 2 else normal
            val available = mono.size.toDouble() * RATE / rate / (if (lp) 2 else 1)
            val extra = (available.toInt() - count).coerceIn(0, if (lp) 110 else 220)
            val samples = resample(mono, rate, count + extra, lp)
            // Same post-roll splice and gain ceiling as tools/tape.py.
            if (extra >= 16) {
                for (i in 0 until extra) {
                    val end = samples[count + i]
                    samples[i] = end + (samples[i] - end) * i / (extra - 1)
                }
            } else {
                val fade = if (lp) 28 else 55
                for (i in 0 until fade) {
                    samples[i] *= i.toFloat() / fade
                    samples[count - 1 - i] *= i.toFloat() / fade
                }
            }
            var peak = 0f
            for (i in 0 until count) peak = max(peak, abs(samples[i]))
            require(peak >= 8f) { "No audible signal. Try another section or check the microphone." }
            val gain = min(16f, 20000f / peak)
            return Tape(ShortArray(count) { (samples[it] * gain).roundToInt().toShort() }, lp)
        }

        // Windowed sinc with 64 fractional phases. Low-pass before decimating,
        // particularly important for LP, whose Nyquist limit is only 2756 Hz.
        private fun resample(pcm: ShortArray, rate: Int, count: Int, lp: Boolean): FloatArray {
            val step = rate.toDouble() * (if (lp) 2 else 1) / RATE
            val cutoff = 0.9 / max(step, 1.0)
            val radius = ceil(6 / cutoff).toInt()
            val filters = Array(64) { phase ->
                val taps = FloatArray(radius * 2) { i ->
                    val x = i - radius + 1 - phase / 64.0
                    val sinc = if (x == 0.0) cutoff else sin(PI * x * cutoff) / (PI * x)
                    (sinc * (1 + cos(PI * x / radius))).toFloat()
                }
                val sum = taps.sum()
                for (i in taps.indices) taps[i] /= sum
                taps
            }
            return FloatArray(count) { i ->
                val pos = (i * step * 64).roundToInt()
                val kernel = filters[pos and 63]
                val start = (pos shr 6) - radius + 1
                var sample = 0f
                for (j in max(0, -start) until min(kernel.size, pcm.size - start))
                    sample += pcm[start + j] * kernel[j]
                sample
            }
        }

        /** A playable first loop, generated locally without any bundled recordings. */
        fun firstLight(): Tape {
            val notes = intArrayOf(147, 220, 330, 440, 554, 660, 880, 739)
            val pcm = ShortArray(6 * RATE)
            for ((i, hz) in notes.withIndex()) {
                for (j in pcm.indices) {
                    val t = j.toDouble() / RATE
                    val phase = 2 * PI * t * hz
                    val env = min(1.0, t * 80) * exp(-t * 1.4) * min(1.0, (6 - t) * 10)
                    val k = (j + i * pcm.size / notes.size) % pcm.size
                    pcm[k] = (pcm[k] + 8000 * env * (sin(phase) + 0.23 * sin(phase * 2.003))).toInt().toShort()
                }
            }
            return Tape(pcm, false)
        }
    }
}
