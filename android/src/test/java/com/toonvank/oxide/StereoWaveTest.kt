// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import org.junit.Assert.*
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.io.RandomAccessFile
import javax.sound.sampled.AudioSystem

class StereoWaveTest {
    @get:Rule val folder = TemporaryFolder()

    @Test fun savesStereoWithoutMixingOrNormalizing() {
        val file = File(folder.root, "performance.wav")
        val samples = shortArrayOf(-32768, 0, 0, 16384, -1, 1)
        StereoWave(file, 48000).use { writer ->
            val meter = writer.append(samples, samples.size)
            assertEquals(1f, meter.left, 0f)
            assertEquals(.5f, meter.right, 0f)
            repeat(16000) { writer.append(samples, samples.size) }
        }
        AudioSystem.getAudioInputStream(file).use { audio ->
            assertEquals(2, audio.format.channels)
            assertEquals(48000f, audio.format.sampleRate, 0f)
            assertEquals(48003L, audio.frameLength)
            val first = ByteArray(12)
            assertEquals(12, audio.read(first))
            assertArrayEquals(byteArrayOf(0, -128, 0, 0, 0, 0, 0, 64, -1, -1, 1, 0), first)
        }
    }

    @Test fun recoversOnlyCompleteFramesAfterInterruption() {
        val file = File(folder.root, "interrupted.wav")
        StereoWave(file, 44100).use { it.append(shortArrayOf(1, 2, 3, 4), 4) }
        RandomAccessFile(file, "rw").use {
            it.seek(4)
            it.write(byteArrayOf(36, 0, 0, 0))
            it.seek(40)
            it.writeInt(0)
            it.seek(it.length())
            it.write(1)
        }
        assertEquals(2L, StereoWave.inspect(file)?.frames)
        assertEquals(52L, file.length())
        assertEquals(2, AudioSystem.getAudioFileFormat(file).frameLength)
    }
}
