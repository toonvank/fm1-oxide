// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import android.content.Context
import android.hardware.usb.UsbDevice
import android.media.midi.*
import android.os.Build
import android.os.Handler
import android.os.Looper
import kotlinx.coroutines.*
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.channels.awaitClose
import kotlinx.coroutines.flow.callbackFlow
import java.util.concurrent.Executor

class UsbMidi(context: Context) {
    private val manager = context.getSystemService(MidiManager::class.java)
    private val main = Handler(Looper.getMainLooper())

    @Suppress("DEPRECATION")
    private fun devices(): List<MidiDeviceInfo> {
        val midi = manager ?: return emptyList()
        val all = if (Build.VERSION.SDK_INT >= 33)
            midi.getDevicesForTransport(MidiManager.TRANSPORT_MIDI_BYTE_STREAM)
        else midi.devices.toList()
        return all.filter { info ->
            val usb = info.properties.getParcelable<UsbDevice>(MidiDeviceInfo.PROPERTY_USB_DEVICE)
            val name = info.properties.getString(MidiDeviceInfo.PROPERTY_NAME).orEmpty()
            info.type == MidiDeviceInfo.TYPE_USB && info.inputPortCount > 0 && info.outputPortCount > 0 &&
                ((usb?.vendorId == 0x1209 && usb.productId == 1) ||
                    name.contains("OXIDE", true) || name.contains("FM-1", true))
        }
    }

    @Suppress("DEPRECATION")
    val count = callbackFlow {
        val callback = object : MidiManager.DeviceCallback() {
            override fun onDeviceAdded(device: MidiDeviceInfo) { trySend(devices().size) }
            override fun onDeviceRemoved(device: MidiDeviceInfo) { trySend(devices().size) }
        }
        if (Build.VERSION.SDK_INT >= 33)
            manager?.registerDeviceCallback(MidiManager.TRANSPORT_MIDI_BYTE_STREAM,
                Executor { main.post(it) }, callback)
        else manager?.registerDeviceCallback(callback, main)
        trySend(if (manager == null) -1 else devices().size)
        awaitClose { manager?.unregisterDeviceCallback(callback) }
    }

    private suspend fun open(info: MidiDeviceInfo): MidiDevice = withTimeoutOrNull(5000) {
        suspendCancellableCoroutine { continuation ->
            manager!!.openDevice(info, { device ->
                continuation.resume(device) { _, value, _ -> value?.close() }
            }, main)
        }
    } ?: error("Could not open the FM-1. Close other MIDI apps and reconnect.")

    suspend fun send(tape: Tape, deck: Destination, progress: (Int) -> Unit) =
        connect { Protocol.send(tape, deck, progress, it) }

    suspend fun receive(progress: (Int) -> Unit) =
        connect { Protocol.receive(progress, exchange = it) }

    suspend fun <T> connect(transfer: suspend (Exchange) -> T): T {
        val info = devices().singleOrNull() ?: error("Connect one FM-1 over USB MIDI.")
        return open(info).use { device ->
            val replies = Channel<Reply>(32)
            val parser = Protocol.Replies { replies.trySend(it) }
            val receiver = object : MidiReceiver() {
                override fun onSend(data: ByteArray, offset: Int, count: Int, timestamp: Long) =
                    parser.feed(data, offset, count)
            }
            val unavailable = "FM-1 MIDI port busy. Close other MIDI apps."
            (device.openOutputPort(0) ?: error(unavailable)).use { rx ->
                rx.connect(receiver)
                (device.openInputPort(0) ?: error(unavailable)).use { tx ->
                    transfer { message ->
                        currentCoroutineContext().ensureActive()
                        tx.send(message, 0, message.size)
                        withTimeoutOrNull(1000) {
                            var reply = replies.receive()
                            while (reply.sequence != message[4].toInt()) reply = replies.receive()
                            reply
                        }
                    }
                }
            }
        }
    }
}
