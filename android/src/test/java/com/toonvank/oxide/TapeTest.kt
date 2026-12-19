// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import kotlinx.coroutines.runBlocking
import org.junit.Assert.*
import org.junit.Test
import java.security.MessageDigest
import kotlin.math.*

class TapeTest {
    @Test fun matchesDesktopAcrossSequenceWraps() {
        // SHA-256 of concatenated tools/oxide_usb.py frames for maximum LP,
        // including the initial query and a short last chunk.
        val data = "OXT2".toByteArray() + ByteArray(176400) { it.toByte() }
        val tape = Tape.read(data)
        assertArrayEquals(data, tape.bytes())
        val expected = mapOf(
            Destination.SELECTED to "424524d9a42da16d84c96064d577da5b394315f3a3a69ac200c4ed6f23dc2ef3",
            Destination.A to "6dd3884a17606e2e4db4a48c13c6268290b85e0e6a1d71f23be1db893d96da97",
            Destination.B to "ea9aec61700010e4ff9d75b68e52673762bd7bb227912482fa4651f7c706b0e9"
        )
        for ((deck, hash) in expected) {
            val digest = MessageDigest.getInstance("SHA-256")
            Protocol.packets(tape, deck).forEachIndexed { index, bytes -> digest.update(Protocol.frame(index, bytes)) }
            assertEquals(hash, digest.digest().joinToString("") { "%02x".format(it) })
        }
    }

    @Test fun splitAcksAndRetries() = runBlocking {
        val received = mutableListOf<Pair<Int, Int>>()
        val parser = Protocol.Replies { received.add(it.sequence to it.status) }
        val bytes = byteArrayOf(1, -16, 125, 79, -8, 88, 10, 7, -9, -16, 125, 79, 88, 10, 0, -9)
        parser.feed(bytes, 1, 5)
        parser.feed(bytes, 6, bytes.size - 6)
        assertEquals(listOf(10 to 7, 10 to 0), received)
        val sent = mutableListOf<ByteArray>()
        var progress = 0
        Protocol.send(Tape.firstLight(), Destination.A, { progress = it }) {
            sent.add(it)
            if (sent.size == 4) null else Reply(it[4].toInt(), if (sent.size == 3) 7 else 0)
        }
        assertArrayEquals(sent[2], sent[3])
        assertArrayEquals(sent[3], sent[4])
        assertEquals(100, progress)
    }

    @Test fun refusesToFallBackToAnotherTape() {
        var count = 0
        assertThrows(IllegalStateException::class.java) {
            runBlocking {
                Protocol.send(Tape.firstLight(), Destination.B, {}) { Reply(it[4].toInt(), if (++count == 1) 0 else 4) }
            }
        }
        assertEquals(2, count)
    }

    @Test fun resamplingPreservesPitchAndSuppressesAlias() {
        val source = ShortArray(48000 * 16) {
            val t = it * 2 * PI / 48000
            (10000 * sin(317 * t) + 15000 * sin(7320 * t)).roundToInt().toShort()
        }
        for (seconds in listOf(1, 8, 9, 16)) {
            val tape = Tape.cut(source, 48000, seconds * 1000)
            assertEquals(seconds > 8, tape.lp)
            assertEquals(seconds.toFloat(), tape.seconds, 0.0002f)
            val crossings = (1 until tape.pcm.size).count { tape.pcm[it - 1] <= 0 && tape.pcm[it] > 0 }
            assertTrue(abs(crossings - seconds * 317) < 3)
            assertTrue(tape.pcm.all { abs(it.toInt()) <= 20000 })
        }
    }
}
