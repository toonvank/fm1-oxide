// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import android.annotation.SuppressLint
import android.content.Context
import android.hardware.usb.UsbManager
import android.media.*
import android.os.SystemClock
import kotlinx.coroutines.*
import java.io.File

object PerformanceAudio {
    private const val RESERVE = 16L * 1024 * 1024
    private fun directory(context: Context) = File(context.filesDir, "performances")

    fun list(context: Context): List<Performance> = directory(context).listFiles().orEmpty()
        .filter { it.extension == "wav" }
        .sortedByDescending { it.name }
        .mapNotNull { StereoWave.inspect(it) }

    private fun device(context: Context): AudioDeviceInfo {
        val sources = context.getSystemService(AudioManager::class.java)
            .getDevices(AudioManager.GET_DEVICES_INPUTS).filter {
                it.type == AudioDeviceInfo.TYPE_USB_DEVICE || it.type == AudioDeviceInfo.TYPE_USB_HEADSET
            }
        val named = sources.filter {
            it.productName.contains("OXIDE", true) || it.productName.contains("FM-1", true)
        }
        // Some Android audio drivers expose just "USB Audio". Only accept an
        // anonymous route if it is the sole source and the FM-1 is the only USB peripheral.
        val usb = context.getSystemService(UsbManager::class.java)?.deviceList?.values?.singleOrNull()
        val input = named.singleOrNull() ?: sources.singleOrNull()?.takeIf {
            usb?.vendorId == 0x1209 && usb.productId == 1
        } ?: error("Connect one FM-1 with USB audio enabled. No stereo FM-1 input found.")
        check(input.channelCounts.isEmpty() || 2 in input.channelCounts) { "FM-1 stereo input unavailable." }
        return input
    }

    @SuppressLint("MissingPermission") // Activity requests RECORD_AUDIO before starting the capture.
    suspend fun record(context: Context, stop: () -> Boolean, meter: (StereoLevels) -> Unit): Performance {
        val input = device(context)
        val rate = if (input.sampleRates.isEmpty() || 44100 in input.sampleRates) 44100 else 48000
        val dir = directory(context)
        check(dir.isDirectory || dir.mkdirs()) { "Unable to open the recordings folder." }
        check(dir.usableSpace > RESERVE) { "Free some space on your phone before recording." }
        val file = File(dir, "OXIDE-${System.currentTimeMillis()}.wav")
        val format = AudioFormat.Builder().setSampleRate(rate).setEncoding(AudioFormat.ENCODING_PCM_16BIT)
            .setChannelMask(AudioFormat.CHANNEL_IN_STEREO).build()
        val minimum = AudioRecord.getMinBufferSize(rate, format.channelMask, format.encoding)
        check(minimum > 0) { "Android could not open a stereo input." }
        val recorder = AudioRecord.Builder().setAudioSource(MediaRecorder.AudioSource.UNPROCESSED)
            .setAudioFormat(format).setBufferSizeInBytes(maxOf(65536, minimum)).build()
        try {
            check(recorder.channelCount == 2 && recorder.setPreferredDevice(input)) {
                "Could not select the FM-1 stereo input."
            }
            recorder.startRecording()
            check(recorder.recordingState == AudioRecord.RECORDSTATE_RECORDING) { "USB audio input busy." }
            val block = ShortArray(4096)
            val deadline = SystemClock.elapsedRealtime() + 2000
            while (recorder.routedDevice?.id != input.id && !stop()) {
                check(SystemClock.elapsedRealtime() < deadline) { "Android did not route stereo audio from the FM-1." }
                delay(20)
            }
            StereoWave(file, rate).use { wav ->
                var nextCheck = rate.toLong()
                while (!stop()) {
                    currentCoroutineContext().ensureActive()
                    val count = recorder.read(block, 0, block.size)
                    // Routing preference alone is not binding. Discard a block if
                    // Android switches to the phone microphone on disconnect.
                    check(count > 0 && recorder.routedDevice?.id == input.id) {
                        "FM-1 audio disconnected. Recording stopped."
                    }
                    meter(wav.append(block, count))
                    if (wav.frames >= nextCheck) {
                        check(dir.usableSpace > RESERVE) { "Storage low. Recording stopped." }
                        nextCheck += rate
                    }
                }
                check(wav.frames > 0) { "Recording stopped before audio arrived." }
                return Performance(file, rate, wav.frames)
            }
        } finally {
            recorder.release()
        }
    }

    suspend fun play(take: Performance, position: (Int) -> Unit) {
        val player = MediaPlayer()
        try {
            player.setDataSource(take.file.absolutePath)
            player.prepare()
            player.start()
            while (player.isPlaying) {
                position(player.currentPosition / 1000)
                delay(150)
            }
        } finally {
            player.release()
        }
    }
}
