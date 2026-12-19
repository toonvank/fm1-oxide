// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import java.nio.ByteBuffer
import java.nio.ByteOrder.LITTLE_ENDIAN
import java.util.zip.CRC32
import kotlin.random.Random

/** OXS1 carries the original companded codes, so repeated restores never requantize the audio. */
class Session(val header: ByteArray, val reels: ByteArray) {
    init {
        require(reels.size == size(header)) { "Incomplete session." }
    }

    fun duration(deck: Int): Int {
        val at = 212 + deck * 24
        val samples = ByteBuffer.wrap(header).order(LITTLE_ENDIAN).getInt(at)
        val lp = header[at + 20].toInt() and 1
        return samples * 1000 * (lp + 1) / RATE
    }

    /** Same key order as M. Show a saved mix without a USB connection. */
    fun mix(): List<Int> {
        val data = ByteBuffer.wrap(header).order(LITTLE_ENDIAN)
        val values = mutableListOf<Int>()
        repeat(2) { d ->
            val settings = 4 + 40 * d
            val flags = header[232 + 24 * d].toInt()
            values.addAll(listOf(header[84 + d].toInt(), header[86 + d].toInt(),
                (flags shr 4) and 1, data.getInt(settings + 12),
                100 - ((header[settings + 36].toInt() and 255) shr 1),
                header[208 + d].toInt(), data.getInt(settings + 28), (flags shr 3) and 1))
        }
        values.addAll(listOf(header[114].toInt(), data.getInt(20), data.getInt(24), header[261].toInt()))
        repeat(16) { values.add(100 - header[128 + it * 5].toInt()) }
        if (header[125] == 0xd7.toByte()) repeat(2) { deck ->
            for (at in listOf(126 + deck, 210 + deck)) {
                val pair = header[at].toInt() and 255
                values.add(10 * (pair and 15).coerceAtMost(10))
                values.add(10 * (pair shr 4).coerceAtMost(10))
            }
            values.add(header[96 + deck * 13].toInt())
        }
        return values
    }

    fun encode(): ByteArray {
        val crc = CRC32().apply { update(header); update(reels) }
        return ByteBuffer.allocate(HEADER + reels.size + 4).order(LITTLE_ENDIAN)
            .put(header).put(reels).putInt(crc.value.toInt()).array()
    }

    companion object {
        const val HEADER = 264
        const val MAX_BYTES = HEADER + 2 * MAX_SAMPLES + 4

        fun size(header: ByteArray): Int {
            val data = ByteBuffer.wrap(header).order(LITTLE_ENDIAN)
            require(header.size == HEADER && data.getInt(0) == 0x3153584f &&
                data.getInt(4) == 0x4f584432 && data.getInt(44) == 0x4f584432 &&
                header[260].toInt() in 0..1 && header[261].toInt() in 0..2) { "Unsupported OXIDE session." }
            return listOf(212, 236).sumOf { at ->
                val count = data.getInt(at)
                require(count in RATE..MAX_SAMPLES && data.getInt(at + 4) in 0 until count &&
                    header[at + 21].toInt() in 0..7 && header[at + 22] >= 0 &&
                    header[at + 23].toInt() in 0..1) { "Invalid session deck." }
                count
            }
        }

        fun decode(bytes: ByteArray): Session {
            require(bytes.size in HEADER + 2 * RATE + 4..MAX_BYTES) { "Invalid session length." }
            val end = bytes.size - 4
            val crc = CRC32().apply { update(bytes, 0, end) }
            require(crc.value.toInt() == ByteBuffer.wrap(bytes).order(LITTLE_ENDIAN).getInt(end)) {
                "Damaged session. Check the original file."
            }
            return Session(bytes.copyOfRange(0, HEADER), bytes.copyOfRange(HEADER, end))
        }
    }
}

/** One connection, one request in flight. Probe read-only capabilities before any edits. */
class Remote(private val exchange: Exchange) {
    private var sequence = 0
    private var extended = true

    private fun command(op: Char, token: Int, offset: Int? = null): ByteArray {
        val buffer = ByteBuffer.allocate(if (offset == null) 5 else 9).order(LITTLE_ENDIAN)
            .put(op.code.toByte()).putInt(token)
        if (offset != null) buffer.putInt(offset)
        return buffer.array()
    }

    private suspend fun call(payload: ByteArray): ByteArray {
        val reply = Protocol.request(sequence++, payload, exchange)
        return when (reply?.status) {
            0 -> reply.payload ?: byteArrayOf()
            1 if payload[0] == 'M'.code.toByte() && extended -> {
                // Session firmware predating FEEL accepts only M + nonce.
                extended = false
                call(payload.copyOf(5))
            }
            4 -> error("Sessions and live mixing need OXIDE session firmware. Single tapes still work in Library.")
            8 -> error("FM-1 busy. Stop Journey or finish the active transfer or bounce.")
            9 -> error("Wait for both decks to finish one lap and cancel queued SEQ replacements.")
            null -> error("No reply. Check the FM-1 connection and firmware.")
            else -> error("The FM-1 refused this operation (${reply.status}).")
        }
    }

    suspend fun mixer(): List<Int> {
        val request = command('M', Random.nextInt())
        val raw = call(if (extended) request + 2.toByte() else request)
        check(raw.size == (if (extended) 50 else 40)) { "Unsupported mixer version." }
        return raw.drop(4).map { it.toInt() }
    }

    suspend fun adjust(key: Int, value: Int) {
        require(key in 0..(if (extended) 45 else 35) && value in -100..100)
        call(byteArrayOf('V'.code.toByte(), key.toByte(), value.toByte()))
    }

    suspend fun snapshot(progress: (Int) -> Unit): Session {
        val token = Random.nextInt(1, Int.MAX_VALUE)
        try {
            val response = call(command('S', token))
            val header = response.copyOfRange(4, response.size)
            val reels = ByteArray(Session.size(header))
            for (at in reels.indices step 256) {
                val raw = call(command('F', token, at))
                val count = minOf(256, reels.size - at)
                check(raw.size == 8 + count) { "Incomplete tape data. Try saving again." }
                raw.copyInto(reels, at, 8)
                progress((at + count) * 100 / reels.size)
            }
            return Session(header, reels)
        } finally {
            Protocol.release(sequence++, token, exchange)
        }
    }

    suspend fun restore(session: Session, progress: (Int) -> Unit) {
        val token = Random.nextInt(1, Int.MAX_VALUE)
        val reels = session.reels
        try {
            call(command('U', token) + session.header)
            for (at in reels.indices step 256) {
                val end = minOf(at + 256, reels.size)
                call(command('W', token, at) + reels.copyOfRange(at, end))
                progress(end * 99 / reels.size)
            }
            call(command('C', token))
            progress(100)
        } finally {
            Protocol.release(sequence++, token, exchange)
        }
    }
}
