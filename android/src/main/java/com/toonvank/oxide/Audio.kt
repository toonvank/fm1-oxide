// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import android.annotation.SuppressLint
import android.content.Context
import android.media.*
import android.net.Uri
import android.provider.OpenableColumns
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.delay
import kotlinx.coroutines.ensureActive
import java.nio.ByteOrder
import kotlin.math.roundToInt

/** Decode just the requested window even for a long recording or a video. */
object Audio {
    fun name(context: Context, uri: Uri): String {
        require(uri.scheme == "content") { "Choose a local audio or video file." }
        return context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME),
            null, null, null)?.use { if (it.moveToFirst()) it.getString(0) else null } ?: "Audio"
    }

    fun readFile(context: Context, uri: Uri, limit: Int): ByteArray {
        val bytes = ByteArray(limit + 1)
        var used = 0
        context.contentResolver.openInputStream(uri)!!.use { stream ->
            while (used < bytes.size) {
                val count = stream.read(bytes, used, bytes.size - used)
                if (count < 0) break
                used += count
            }
        }
        require(used <= limit) { "File too large for OXIDE." }
        return bytes.copyOf(used)
    }

    suspend fun decode(context: Context, uri: Uri, startMs: Int, lengthMs: Int, onDuration: (Int) -> Unit): Tape {
        val extractor = MediaExtractor()
        try {
            extractor.setDataSource(context, uri, null)
            val track = (0 until extractor.trackCount).firstOrNull {
                extractor.getTrackFormat(it).getString(MediaFormat.KEY_MIME)?.startsWith("audio/") == true
            } ?: error("No audio track found.")
            extractor.selectTrack(track)
            val format = extractor.getTrackFormat(track)
            val duration = if (format.containsKey(MediaFormat.KEY_DURATION))
                (format.getLong(MediaFormat.KEY_DURATION) / 1000).coerceIn(0, Int.MAX_VALUE.toLong()).toInt()
            else 0
            onDuration(duration)
            if (startMs > 0) extractor.seekTo(startMs * 1000L, MediaExtractor.SEEK_TO_PREVIOUS_SYNC)
            val codec = MediaCodec.createDecoderByType(format.getString(MediaFormat.KEY_MIME)!!)
            try {
                codec.configure(format, null, null, 0)
                codec.start()
                return drain(extractor, codec, startMs, lengthMs)
            } finally {
                codec.release()
            }
        } finally {
            extractor.release()
        }
    }

    private suspend fun drain(extractor: MediaExtractor, codec: MediaCodec, startMs: Int, lengthMs: Int): Tape {
        val info = MediaCodec.BufferInfo()
        var rate = 0
        var pcm = ShortArray(0)
        var used = 0
        var finished = false
        var idle = 0
        while (rate == 0 || used < pcm.size) {
            currentCoroutineContext().ensureActive()
            if (!finished) {
                val slot = codec.dequeueInputBuffer(5000)
                if (slot >= 0) {
                    val size = extractor.readSampleData(codec.getInputBuffer(slot)!!, 0)
                    finished = size < 0
                    if (finished) codec.queueInputBuffer(slot, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                    else {
                        codec.queueInputBuffer(slot, 0, size, extractor.sampleTime, 0)
                        extractor.advance()
                    }
                }
            }
            val slot = codec.dequeueOutputBuffer(info, 10000)
            if (slot < 0) {
                check(++idle < 500) { "The audio decoder stopped responding." }
                continue
            }
            idle = 0
            if (info.size > 0 && info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0) {
                val format = codec.getOutputFormat(slot)
                val hz = format.getInteger(MediaFormat.KEY_SAMPLE_RATE)
                val channels = format.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
                val encoding = if (format.containsKey(MediaFormat.KEY_PCM_ENCODING))
                    format.getInteger(MediaFormat.KEY_PCM_ENCODING) else AudioFormat.ENCODING_PCM_16BIT
                check(hz in 8000..192000 && channels in 1..32 && (rate == 0 || hz == rate)) {
                    "Unsupported audio format."
                }
                val width = when (encoding) {
                    AudioFormat.ENCODING_PCM_16BIT -> 2
                    AudioFormat.ENCODING_PCM_FLOAT -> 4
                    else -> error("Use a 16-bit audio file.")
                }
                if (rate == 0) {
                    rate = hz
                    pcm = ShortArray(((lengthMs + 20L) * rate / 1000).toInt())
                }
                val samples = codec.getOutputBuffer(slot)!!.order(ByteOrder.nativeOrder())
                val frames = info.size / (channels * width)
                val skip = ((startMs * 1000L - info.presentationTimeUs) * hz / 1000000)
                    .coerceIn(0, frames.toLong()).toInt()
                samples.position(info.offset + skip * channels * width)
                repeat(minOf(frames - skip, pcm.size - used)) {
                    var sum = 0
                    repeat(channels) {
                        sum += if (width == 2) samples.short.toInt()
                        else (samples.float.coerceIn(-1f, 1f) * 32767).roundToInt()
                    }
                    pcm[used++] = (sum / channels).toShort()
                }
            }
            codec.releaseOutputBuffer(slot, false)
            if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
        }
        check(used > 0) { "No audio at this position." }
        return Tape.cut(pcm.copyOf(used), rate, lengthMs)
    }

    @SuppressLint("MissingPermission") // The activity requests RECORD_AUDIO before calling this.
    suspend fun record(context: Context, lengthMs: Int, stop: () -> Boolean, progress: (Int) -> Unit): Tape {
        val rate = 44100
        val input = AudioFormat.CHANNEL_IN_MONO
        val format = AudioFormat.ENCODING_PCM_16BIT
        val mic = AudioRecord(MediaRecorder.AudioSource.MIC, rate, input, format,
            maxOf(16384, AudioRecord.getMinBufferSize(rate, input, format)))
        val pcm = ShortArray(((lengthMs + 20L) * rate / 1000).toInt())
        var used = 0
        try {
            // The FM-1 itself advertises an audio input to Android. Prefer the
            // phone's microphone even when the keyboard is already plugged in.
            val devices = context.getSystemService(AudioManager::class.java).getDevices(AudioManager.GET_DEVICES_INPUTS)
            devices.firstOrNull { it.type == AudioDeviceInfo.TYPE_BUILTIN_MIC }?.let { mic.preferredDevice = it }
            mic.startRecording()
            check(mic.recordingState == AudioRecord.RECORDSTATE_RECORDING) { "Microphone unavailable." }
            while (used < pcm.size && !stop()) {
                currentCoroutineContext().ensureActive()
                val n = mic.read(pcm, used, minOf(2048, pcm.size - used))
                check(n > 0) { "Microphone disconnected." }
                used += n
                progress(used * 100 / pcm.size)
            }
        } finally {
            mic.release()
        }
        return Tape.cut(pcm.copyOf(used), rate, lengthMs)
    }

    suspend fun preview(tape: Tape, progress: (Float) -> Unit) {
        val pcm = if (tape.lp) ShortArray(tape.pcm.size * 2) { tape.pcm[it / 2] } else tape.pcm
        val player = AudioTrack.Builder().setTransferMode(AudioTrack.MODE_STATIC)
            .setAudioFormat(AudioFormat.Builder().setSampleRate(RATE).setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
            .setBufferSizeInBytes(pcm.size * 2).build()
        try {
            check(player.write(pcm, 0, pcm.size) == pcm.size)
            check(player.setLoopPoints(0, pcm.size, -1) == AudioTrack.SUCCESS)
            player.play()
            while (true) {
                progress((player.playbackHeadPosition % pcm.size).toFloat() / pcm.size)
                delay(32)
            }
        } finally {
            player.release()
        }
    }
}
