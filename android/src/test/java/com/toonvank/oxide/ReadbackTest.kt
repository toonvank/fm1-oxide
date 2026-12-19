// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import kotlinx.coroutines.*
import org.junit.Assert.*
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder.LITTLE_ENDIAN

class ReadbackTest {
    private val token = 0x53534f4d // MOSS
    private val pcm = ByteArray(MAX_SAMPLES * 2) { (it * 127).toByte() }

    private fun block(offset: Int, tag: String = "OXT2"): ByteArray {
        val len = minOf(256, pcm.size - offset)
        return ByteBuffer.allocate(16 + len).order(LITTLE_ENDIAN).putInt(token)
            .putInt(offset).putInt(pcm.size).put(tag.toByteArray()).put(pcm, offset, len).array()
    }

    @Test fun fragmentedReadWithCorruptionAndStaleReplies() = runBlocking {
        var offset = 0
        var retry = 0
        var closed = false
        var progress = -1
        val tape = Protocol.receive({ assertTrue(it >= progress); progress = it }, token) { frame ->
            val seq = frame[4].toInt()
            when {
                frame.contentEquals(Protocol.frame(0, "?".toByteArray())) -> Reply(0, 0)
                frame.contentEquals(Protocol.frame(691, "XMOSS".toByteArray())) -> {
                    closed = true
                    Reply(seq, 0)
                }
                else -> {
                    val request = ByteBuffer.allocate(9).order(LITTLE_ENDIAN)
                        .put("RMOSS".toByteArray()).putInt(offset)
                    assertArrayEquals(Protocol.frame(1 + offset / 256, request.array()), frame)
                    val raw = block(offset)
                    if (offset == 128 * 256 && retry++ == 0) raw.fill(0, 4, 8) // Previous sequence cycle.
                    if (offset == 256 && retry++ == 0) raw[0] = 0 // Other session.
                    val packed = Protocol.frame(seq, raw)
                    val wire = packed.copyOfRange(0, 5) + 0.toByte() + packed.copyOfRange(5, packed.size)
                    if (offset == 0 && retry++ == 0) wire[25] = (wire[25].toInt() xor 2).toByte()
                    var result: Reply? = null
                    val parser = Protocol.Replies { result = it }
                    for (i in wire.indices step 11) parser.feed(wire, i, minOf(11, wire.size - i))
                    if (raw.contentEquals(block(offset)) && result != null) {
                        offset += raw.size - 16
                        retry = 0
                    }
                    result
                }
            }
        }
        assertTrue(closed)
        assertEquals(100, progress)
        assertArrayEquals("OXT2".toByteArray() + pcm, tape.bytes())
    }

    @Test fun changedFormatDiscardsPartialRead() {
        var requests = 0
        assertThrows(IllegalStateException::class.java) {
            runBlocking {
                Protocol.receive({}, token) {
                    when (++requests) {
                        1 -> Reply(0, 0)
                        2 -> Reply(1, 0, block(0))
                        3 -> Reply(2, 0, block(256, "OXT1"))
                        else -> Reply(3, 0)
                    }
                }
            }
        }
        assertEquals(4, requests)
    }

    @Test fun cancellationReleasesDeckEvenIfFirstResponseLost() = runBlocking {
        val frames = mutableListOf<String>()
        val job = launch {
            Protocol.receive({}, token) {
                currentCoroutineContext().ensureActive()
                frames.add(it.joinToString("") { b -> "%02x".format(b) })
                if (frames.size == 2) awaitCancellation()
                Reply(it[4].toInt(), 0)
            }
        }
        yield()
        job.cancelAndJoin()
        // Independent frames from tools/oxide_usb.py: query, R, X.
        assertEquals(listOf("f07d4f58003f600a26460cf7", "f07d4f5801521a3d1a350a000000004005767b13f7",
            "f07d4f5802581a3d1a356a741b0d7e02f7"), frames)
    }
}
