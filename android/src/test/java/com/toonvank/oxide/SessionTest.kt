// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import kotlinx.coroutines.runBlocking
import org.junit.Assert.*
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder.LITTLE_ENDIAN

class SessionTest {
    private fun example(): Session {
        val header = ByteBuffer.allocate(264).order(LITTLE_ENDIAN)
        header.putInt(0, 0x3153584f).putInt(4, 0x4f584432).putInt(44, 0x4f584432)
        header.putInt(212, RATE).putInt(236, RATE + 1).put(256, 1)
        header.put(84, 84).put(85, 77).put(87, -41).putInt(72, 9)
        header.put(114, -12).put(173, 64).put(209, 5)
        return Session(header.array(), ByteArray(2 * RATE + 1) { (it * 127).toByte() })
    }

    @Test fun portableSessionKeepsNativeAudioAndSignedMixerSettings() {
        val session = example()
        val bytes = session.encode()
        val loaded = Session.decode(bytes)
        assertArrayEquals(session.reels, loaded.reels)
        assertEquals(1000, loaded.duration(0))
        assertEquals(2000, loaded.duration(1))
        val mix = loaded.mix()
        assertEquals(listOf(84, 77, -41, 5, 9, -12, 36), listOf(0, 8, 9, 13, 14, 16, 29).map { mix[it] })
        bytes[300] = (bytes[300].toInt() xor 1).toByte()
        assertThrows(IllegalArgumentException::class.java) { Session.decode(bytes) }
        val invalid = session.header.copyOf()
        ByteBuffer.wrap(invalid).order(LITTLE_ENDIAN).putInt(216, RATE)
        assertThrows(IllegalArgumentException::class.java) { Session(invalid, session.reels) }
    }

    @Test fun unsupportedFirmwareStopsBeforeAnyWrites() {
        val commands = mutableListOf<Char>()
        val remote = Remote {
            commands.add((it[5].toInt() and 127).toChar())
            Reply(it[4].toInt(), 4)
        }
        assertThrows(IllegalStateException::class.java) {
            runBlocking {
                remote.snapshot {}
                remote.restore(example()) {}
            }
        }
        assertEquals(listOf('S', 'X'), commands)
    }

    @Test fun savedFeelDecodesBothDecksAndIgnoresOldPadding() {
        val session = example()
        val h = session.header
        h[126] = 0x47
        h[127] = 0x92.toByte()
        h[210] = 0x23
        h[211] = 0xa5.toByte()
        h[96] = 11
        h[109] = 12
        assertEquals(36, session.mix().size)
        h[125] = 0xd7.toByte()
        assertEquals(listOf(70, 40, 30, 20, 11, 20, 90, 50, 100, 12),
            Session.decode(session.encode()).mix().drop(36))
    }

    @Test fun olderMixerNeedsOnlyOneExtensionProbe() = runBlocking {
        val lengths = mutableListOf<Int>()
        val remote = Remote { frame ->
            lengths.add(frame.size)
            val seq = frame[4].toInt()
            if (frame.size == Protocol.frame(seq, ByteArray(6)).size) Reply(seq, 1)
            else {
                val data = ByteArray(40)
                // Unpack the four nonce bytes after M from the seven-bit wire format.
                for (i in 1..4) data[i - 1] = ((frame[5 + i].toInt() shr i) or
                    (frame[6 + i].toInt() shl (7 - i))).toByte()
                Reply(seq, 0, data)
            }
        }
        repeat(2) { assertEquals(36, remote.mixer().size) }
        assertEquals(listOf(18, 17, 17), lengths)
        assertTrue(runCatching { remote.adjust(36, 10) }.isFailure)
    }

    @Test fun interruptedUploadReleasesBothDecksWithoutCommitting() {
        val commands = mutableListOf<Char>()
        val remote = Remote {
            val op = it[5].toInt().toChar()
            commands.add(op)
            if (op == 'W') null else Reply(it[4].toInt(), 0)
        }
        assertThrows(IllegalStateException::class.java) { runBlocking { remote.restore(example()) {} } }
        assertEquals(listOf('U', 'W', 'W', 'W', 'X'), commands)
    }
}
