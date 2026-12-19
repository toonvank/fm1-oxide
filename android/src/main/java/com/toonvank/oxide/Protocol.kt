// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import java.nio.ByteBuffer
import java.nio.ByteOrder.LITTLE_ENDIAN
import java.util.zip.CRC32
import kotlin.random.Random

data class Reply(val sequence: Int, val status: Int, val payload: ByteArray? = null)
typealias Exchange = suspend (ByteArray) -> Reply?

enum class Destination(val label: String, val suffix: String) {
    SELECTED("On FM-1", ""), A("Tape A", "A"), B("Tape B", "B")
}

/** Byte-stream MIDI, not USB event packets: Android supplies the USB framing. */
object Protocol {
    fun packets(tape: Tape, deck: Destination): Sequence<ByteArray> = sequence {
        val data = tape.bytes()
        yield("?".toByteArray())
        yield(ByteBuffer.allocate(9 + deck.suffix.length).order(LITTLE_ENDIAN)
            .put('B'.code.toByte()).putInt(data.size - 4).put(data, 0, 4)
            .put(deck.suffix.toByteArray()).array())
        for (i in 4 until data.size step 256) {
            val size = minOf(data.size - i, 256)
            yield(ByteBuffer.allocate(size + 5).order(LITTLE_ENDIAN)
                .put('D'.code.toByte()).putInt(i - 4).put(data, i, size).array())
        }
        yield("E".toByteArray())
    }

    fun frame(sequence: Int, payload: ByteArray): ByteArray {
        val crc = CRC32().apply { update(payload) }.value.toInt()
        val data = ByteBuffer.allocate(payload.size + 4).order(LITTLE_ENDIAN)
            .put(payload).putInt(crc).array()
        val out = ByteBuffer.allocate(6 + (data.size * 8 + 6) / 7)
        out.put(0xf0.toByte()).put(0x7d).put('O'.code.toByte()).put('X'.code.toByte())
            .put((sequence and 127).toByte())
        var bits = 0
        var used = 0
        for (b in data) {
            bits = bits or ((b.toInt() and 255) shl used)
            used += 8
            while (used >= 7) {
                out.put((bits and 127).toByte())
                bits = bits ushr 7
                used -= 7
            }
        }
        if (used > 0) out.put(bits.toByte())
        return out.put(0xf7.toByte()).array()
    }

    // MIDI callbacks may split or coalesce messages. Ignore real-time bytes
    // inside SysEx and never interpret a longer export reply as a plain ACK.
    class Replies(private val accept: (Reply) -> Unit) {
        // Header, sequence, status, then at most 16 metadata + 256 PCM + 4 CRC.
        private val data = ByteArray(5 + (276 * 8 + 6) / 7)
        private var size = -1

        private fun unpack(): ByteArray? {
            val length = (size - 5) * 7 / 8
            if (length !in 13..276 || size - 5 != (length * 8 + 6) / 7) return null
            val raw = ByteArray(length)
            var bits = 0
            var used = 0
            var pos = 0
            for (i in 5 until size) {
                bits = bits or (data[i].toInt() shl used)
                used += 7
                if (used >= 8) {
                    raw[pos++] = bits.toByte()
                    bits = bits ushr 8
                    used -= 8
                }
            }
            val crc = CRC32().apply { update(raw, 0, length - 4) }.value.toInt()
            if (bits != 0 || crc != ByteBuffer.wrap(raw).order(LITTLE_ENDIAN).getInt(length - 4)) return null
            return raw.copyOf(length - 4)
        }

        fun feed(bytes: ByteArray, offset: Int, count: Int) {
            for (i in offset until offset + count) {
                val b = bytes[i].toInt() and 255
                when {
                    b >= 0xf8 -> continue
                    b == 0xf0 -> size = 0
                    b == 0xf7 -> {
                        if (size >= 5 && data[0].toInt() == 0x7d && data[1].toInt() == 79 && data[2].toInt() == 88) {
                            val seq = data[3].toInt()
                            if (size == 5) accept(Reply(seq, data[4].toInt()))
                            else if (data[4].toInt() == 0) unpack()?.let { accept(Reply(seq, 0, it)) }
                        }
                        size = -1
                    }
                    b >= 128 || size == data.size -> size = -1
                    size >= 0 -> data[size++] = b.toByte()
                }
            }
        }
    }

    internal suspend fun request(index: Int, payload: ByteArray, exchange: Exchange): Reply? {
        val message = frame(index, payload)
        val echo = when (payload[0].toInt().toChar()) {
            'R', 'F' -> 8
            'S', 'M' -> 4
            else -> 0
        }
        repeat(3) {
            val reply = exchange(message) ?: return@repeat
            if (reply.sequence != (index and 127) || reply.status == 7) return@repeat
            if (reply.status != 0) return reply
            if (echo != 0) {
                val data = reply.payload ?: return@repeat
                // Sequence wraps several times per tape. Match the session and offset too.
                if (data.size <= echo || (0 until echo).any { data[it] != payload[it + 1] }) return@repeat
                if (payload[0] == 'R'.code.toByte() && data.size < 18) return@repeat
            } else if (reply.payload != null) return@repeat
            return reply
        }
        return null
    }

    suspend fun send(tape: Tape, deck: Destination, progress: (Int) -> Unit, exchange: Exchange) {
        val packets = packets(tape, deck)
        val last = 2 + (tape.pcm.size * 2 + 255) / 256
        for ((index, payload) in packets.withIndex()) {
            val status = request(index, payload, exchange)?.status
            when {
                status == 0 -> progress(index * 100 / last)
                index == 0 -> error("No reply from OXIDE. Start the FM-1 normally and check the cable.")
                index == 1 && status == 4 && deck != Destination.SELECTED ->
                    error("Select the tape with GLO + PLAY on the FM-1, then choose On FM-1 here.")
                index == 1 && status == 1 -> error("Stop Journey or finish the bounce before sending.")
                else -> error("Transfer interrupted. Reconnect and resend, or press SEQ on the FM-1 to clear a partial tape.")
            }
        }
    }

    /** Read the deck selected on the keyboard, including on v1.2.1. */
    suspend fun receive(progress: (Int) -> Unit, token: Int = Random.nextInt().let { if (it == 0) 1 else it },
                        exchange: Exchange): Tape {
        require(token != 0)
        check(request(0, "?".toByteArray(), exchange)?.status == 0) {
            "No reply from OXIDE. Start the FM-1 normally and check the cable."
        }
        var index = 1
        var offset = 0
        var tape: ByteArray? = null
        try {
            do {
                val read = ByteBuffer.allocate(9).order(LITTLE_ENDIAN)
                    .put('R'.code.toByte()).putInt(token).putInt(offset).array()
                val reply = request(index++, read, exchange)
                val raw = reply?.payload ?: when (reply?.status) {
                    9 -> error("Select a recorded tape, let it play one lap and cancel any queued SEQ.")
                    null -> error("Read interrupted. Check the USB cable and try again.")
                    else -> error("Cannot read this deck. Stop Journey or finish the bounce and try again.")
                }
                val size = ByteBuffer.wrap(raw).order(LITTLE_ENDIAN).getInt(8)
                val tag = raw.copyOfRange(12, 16)
                check(size in 2 * RATE..2 * MAX_SAMPLES && size % 2 == 0 &&
                    String(tag, Charsets.US_ASCII) in listOf("OXT1", "OXT2") &&
                    raw.size == 16 + minOf(256, size - offset)) { "Invalid tape data. Try reading again." }
                if (tape == null) tape = ByteArray(size + 4).also { tag.copyInto(it) }
                check(tape.size == size + 4 && (0..3).all { tape[it] == tag[it] }) {
                    "Tape format changed during transfer."
                }
                raw.copyInto(tape, 4 + offset, 16)
                offset += raw.size - 16
                progress(offset * 100 / size)
            } while (offset < size)
            return Tape.read(tape!!)
        } finally {
            // Even the first R may have reached the device before a lost reply.
            // Release the write head on cancellation; firmware also times out after 4 s.
            release(index, token, exchange)
        }
    }

    internal suspend fun release(index: Int, token: Int, exchange: Exchange) {
        val close = ByteBuffer.allocate(5).order(LITTLE_ENDIAN).put('X'.code.toByte()).putInt(token)
        withContext(NonCancellable) {
            runCatching { withTimeoutOrNull(1200) { request(index, close.array(), exchange) } }
        }
    }
}
