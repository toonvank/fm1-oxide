// SPDX-License-Identifier: GPL-3.0-only
package com.toonvank.oxide

import android.app.Application
import android.net.Uri
import androidx.compose.runtime.*
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.*
import kotlinx.coroutines.channels.Channel
import java.io.IOException
import java.text.DateFormat
import java.util.Date

enum class Task { IDLE, CUT, RECORD, SEND, RECEIVE, LIBRARY, BACKUP, RESTORE, MIX }
enum class Page { STUDIO, LIBRARY, SESSIONS, MIXER, PERFORMANCES }

class Studio(private val app: Application) : AndroidViewModel(app) {
    val usb = UsbMidi(app)
    var title by mutableStateOf("First light")
    var source by mutableStateOf<Uri?>(null)
    var durationMs by mutableIntStateOf(0)
    var startMs by mutableIntStateOf(0)
    var lengthMs by mutableIntStateOf(7000)
    var micMs by mutableIntStateOf(7000)
    var tape by mutableStateOf<Tape?>(Tape.firstLight())
    var deck by mutableStateOf(Destination.SELECTED)
    var task by mutableStateOf(Task.IDLE)
    var progress by mutableIntStateOf(0)
    var playhead by mutableFloatStateOf(-1f)
    var message by mutableStateOf<String?>(null)
    var error by mutableStateOf<String?>(null)
    var page by mutableStateOf(Page.STUDIO)
    var takes by mutableStateOf<List<Take>>(emptyList())
    var sessions by mutableStateOf<List<SavedSession>>(emptyList())
    var savedMix by mutableStateOf<String?>(null)
    var mix by mutableStateOf<List<Int>?>(null)
    private val pending = linkedMapOf<Int, Int>()
    private val mixerWake = Channel<Unit>(Channel.CONFLATED)
    var previewId by mutableStateOf<Long?>(null)
    var exportId by mutableStateOf<Long?>(null)
    var performances by mutableStateOf<List<Performance>>(emptyList())
    var exporting by mutableStateOf<Performance?>(null)
    var playingWav by mutableStateOf<Performance?>(null)
    var elapsed by mutableIntStateOf(0)
    var capturing by mutableStateOf(false)
    var levels by mutableStateOf<StereoLevels?>(null)
    @Volatile private var finishCapture = false
    private var playback: Job? = null
    private var work: Job? = null
    @Volatile private var stopMic = false

    fun stopPreview() {
        playback?.cancel()
        previewId = null
        playingWav = null
        playhead = -1f
    }

    fun preview(take: Take? = null) {
        if (playback?.isActive == true && previewId == take?.id) return stopPreview()
        stopPreview()
        previewId = take?.id
        playback = viewModelScope.launch {
            try {
                val clip = if (take == null) tape ?: return@launch else library { load(take.id) }
                Audio.preview(clip) { playhead = it }
            } catch (e: CancellationException) {
                throw e
            } catch (_: Exception) {
                previewId = null
                playhead = -1f
                error = "Could not play this clip. Check the phone's media output."
            }
        }
    }

    private fun run(kind: Task, action: suspend () -> Unit) {
        if (task != Task.IDLE) return
        stopPreview()
        progress = 0
        task = kind
        message = null
        error = null
        work = viewModelScope.launch {
            try {
                action()
            } catch (e: CancellationException) {
                if (kind == Task.SEND) message = "Cancelled. If the FM-1 shows USB load, press SEQ or resend."
                if (kind == Task.RECEIVE) message = "Read cancelled."
                if (kind == Task.BACKUP) message = "Session save cancelled."
                if (kind == Task.RESTORE) message = if (task == Task.RESTORE)
                    "Restore stopped. Use the recovery copy to put both tapes back." else "Restore cancelled."
                throw e
            } catch (e: Exception) {
                error = when {
                    task == Task.RESTORE -> "Restore interrupted. Reconnect and restore the recovery copy saved on this phone."
                    kind == Task.MIX && e is IOException -> "Mixer disconnected. Reconnect the FM-1."
                    kind == Task.SEND && e is IOException ->
                        "USB disconnected. Reconnect and resend or press SEQ on the FM-1."
                    kind == Task.RECEIVE && e is IOException -> "USB disconnected. Reconnect and try reading again."
                    kind == Task.LIBRARY && e is IOException -> "Could not write the file. Try another location."
                    kind == Task.CUT && e is IOException -> "Can't open this file. Try a local WAV, MP3, M4A, video or OXT."
                    else -> e.message ?: "Could not complete the operation."
                }
            } finally {
                if (kind == Task.MIX) {
                    pending.clear()
                    mix = null
                }
                task = Task.IDLE
            }
        }
    }

    private suspend fun <T> library(action: TapeLibrary.() -> T) =
        withContext(Dispatchers.IO) { TapeLibrary(app).use { it.action() } }

    fun showLibrary() = run(Task.LIBRARY) {
        takes = library { list() }
        page = Page.LIBRARY
    }

    fun showPerformances() = run(Task.LIBRARY) {
        performances = withContext(Dispatchers.IO) { PerformanceAudio.list(app) }
        page = Page.PERFORMANCES
    }

    // Audio and the MIDI mixer are independent USB interfaces. Keep the
    // recorder alive during mixer edits, including a failed MIDI request.
    fun startCapture() {
        if (capturing || (task != Task.IDLE && task != Task.MIX)) return
        stopPreview()
        message = null
        levels = null
        finishCapture = false
        capturing = true
        viewModelScope.launch {
            try {
                val take = withContext(Dispatchers.IO) {
                    PerformanceAudio.record(app, { finishCapture }) { levels = it }
                }
                performances = listOf(take) + performances
                message = "Stereo WAV saved in Performances."
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                error = e.message ?: "Could not capture USB audio."
                if (page == Page.PERFORMANCES) {
                    performances = withContext(Dispatchers.IO) { PerformanceAudio.list(app) }
                }
            } finally {
                capturing = false
                levels = null
            }
        }
    }

    fun finishCapture() { finishCapture = true }

    fun playPerformance(item: Performance) {
        if (playingWav == item) return stopPreview()
        stopPreview()
        elapsed = 0
        playingWav = item
        playback = viewModelScope.launch {
            try {
                withContext(Dispatchers.IO) { PerformanceAudio.play(item) { elapsed = it } }
                playingWav = null
            } catch (e: CancellationException) {
                throw e
            } catch (_: Exception) {
                playingWav = null
                error = "Could not play this performance."
            }
        }
    }

    fun exportPerformance(uri: Uri?) {
        val item = exporting ?: return
        exporting = null
        if (uri == null) return
        run(Task.LIBRARY) {
            withContext(Dispatchers.IO) {
                val stream = app.contentResolver.openOutputStream(uri, "wt") ?: throw IOException()
                stream.use { out -> item.file.inputStream().use { it.copyTo(out, 65536) } }
            }
            message = "Exported stereo WAV."
        }
    }

    fun deletePerformance(item: Performance) = run(Task.LIBRARY) {
        check(withContext(Dispatchers.IO) { item.file.delete() }) { "Could not delete the recording." }
        performances = performances - item
    }

    fun cutPerformance(item: Performance) = run(Task.CUT) {
        val uri = Uri.fromFile(item.file)
        source = uri
        title = item.file.nameWithoutExtension
        startMs = 0
        lengthMs = 7000
        durationMs = 0
        page = Page.STUDIO
        decode(uri)
    }

    fun closeLibrary() {
        stopPreview()
        message = null
        page = Page.STUDIO
    }

    fun showSessions() = run(Task.LIBRARY) {
        sessions = library { sessions() }
        page = Page.SESSIONS
    }

    fun capture(name: String) = run(Task.BACKUP) {
        val snapshot = withContext(Dispatchers.IO) {
            usb.connect { Remote(it).snapshot { p -> progress = p } }
        }
        task = Task.LIBRARY
        sessions = library { saveSession(name, snapshot); sessions() }
        message = "Saved both decks as “$name”."
    }

    fun restore(item: SavedSession) = run(Task.RESTORE) {
        task = Task.BACKUP
        val target = library { session(item.id) }
        withContext(Dispatchers.IO) {
            usb.connect { exchange ->
                val remote = Remote(exchange)
                val backup = remote.snapshot { progress = it }
                val name = "Recovery · ${DateFormat.getDateTimeInstance().format(Date())}"
                val updated = library { saveSession(name, backup); sessions() }
                withContext(Dispatchers.Main) {
                    sessions = updated
                    progress = 0
                    task = Task.RESTORE
                }
                remote.restore(target) { progress = it }
            }
        }
        message = "Restored “${item.name}”. The previous session is saved as Recovery."
    }

    fun renameSession(item: SavedSession, name: String) = run(Task.LIBRARY) {
        sessions = library { renameSession(item.id, name); sessions() }
    }

    fun deleteSession(item: SavedSession) = run(Task.LIBRARY) {
        sessions = library { deleteSession(item.id); sessions() }
    }

    fun inspect(item: SavedSession) = run(Task.LIBRARY) {
        mix = library { session(item.id).mix() }
        savedMix = item.name
        page = Page.MIXER
    }

    fun closeMixer() {
        if (task == Task.MIX) stop()
        page = if (savedMix == null) Page.STUDIO else Page.SESSIONS
        savedMix = null
        mix = null
    }

    fun adjust(key: Int, value: Int) {
        if (task != Task.MIX) return
        val current = mix ?: return
        mix = current.toMutableList().apply {
            this[key] = value
            if (key == 19 && value != 0) this[(value - 1) * 8 + 2] = 0
        }
        pending[key] = value
        mixerWake.trySend(Unit)
    }

    fun liveMixer() = run(Task.MIX) {
        page = Page.MIXER
        savedMix = null
        // Keep one USB connection. Coalesce rapid slider edits per control and
        // refresh from the panel only when there are no newer gestures.
        withContext(Dispatchers.IO) {
            usb.connect { exchange ->
                val remote = Remote(exchange)
                while (isActive) {
                    val changes = withContext(Dispatchers.Main) { pending.toMap().also { pending.clear() } }
                    for ((key, value) in changes) remote.adjust(key, value)
                    if (changes.isEmpty()) {
                        val values = remote.mixer()
                        withContext(Dispatchers.Main) { if (pending.isEmpty()) mix = values }
                        withTimeoutOrNull(600) { mixerWake.receive() }
                    } else delay(24)
                }
            }
        }
    }

    fun openTake(take: Take) = run(Task.LIBRARY) {
        val clip = library { load(take.id) }
        source = null
        title = take.name
        tape = clip
        closeLibrary()
    }

    fun save(name: String) = run(Task.LIBRARY) {
        val clip = tape ?: return@run
        library { save(name, clip) }
        message = "Saved “$name” to your library."
    }

    fun receive(name: String) = run(Task.RECEIVE) {
        val clip = withContext(Dispatchers.IO) { usb.receive { progress = it } }
        task = Task.LIBRARY
        takes = library { save(name, clip); list() }
        message = "Saved “$name” from the FM-1."
    }

    fun rename(take: Take, name: String) = run(Task.LIBRARY) {
        takes = library { rename(take.id, name); list() }
    }

    fun delete(take: Take) = run(Task.LIBRARY) {
        takes = library { delete(take.id); list() }
    }

    fun export(uri: Uri?) {
        val id = exportId ?: return
        exportId = null
        if (uri == null) return
        run(Task.LIBRARY) {
            library {
                val bytes = if (page == Page.SESSIONS) session(id).encode() else load(id).bytes()
                val out = app.contentResolver.openOutputStream(uri, "wt") ?: throw IOException()
                out.use { it.write(bytes) }
            }
            message = if (page == Page.SESSIONS) "Exported an OXS session." else "Exported an OXT copy."
        }
    }

    fun open(uri: Uri) = run(Task.CUT) {
        val name = withContext(Dispatchers.IO) { Audio.name(app, uri) }
        if (name.endsWith(".oxs", true)) {
            sessions = library {
                val snapshot = Session.decode(Audio.readFile(app, uri, Session.MAX_BYTES))
                saveSession(name.dropLast(4).take(64), snapshot)
                sessions()
            }
            page = Page.SESSIONS
            message = "Imported a session to this phone."
        } else if (name.endsWith(".oxt", true)) {
            val clip = withContext(Dispatchers.IO) { Tape.read(Audio.readFile(app, uri, 4 + 2 * MAX_SAMPLES)) }
            source = null
            tape = clip
            title = name
        } else {
            startMs = 0
            durationMs = 0
            lengthMs = 7000
            source = uri
            title = name
            decode(uri)
        }
    }

    fun trim(start: Int, length: Int) {
        stopPreview()
        tape = null
        message = null
        startMs = start
        lengthMs = length
    }

    fun cut() = run(Task.CUT) { source?.let { decode(it) } }

    private suspend fun decode(uri: Uri) {
        tape = null
        val start = startMs
        val length = lengthMs
        val clip = withContext(Dispatchers.IO) {
            Audio.decode(app, uri, start, length) { durationMs = it }
        }
        lengthMs = (clip.seconds * 1000).toInt().coerceIn(1000, 16000)
        tape = clip
    }

    fun record() = run(Task.RECORD) {
        stopMic = false
        val length = micMs
        val clip = withContext(Dispatchers.IO) {
            Audio.record(app, length, { stopMic }) { percent -> progress = percent }
        }
        source = null
        title = "Mic take"
        tape = clip
    }

    fun send() = run(Task.SEND) {
        val clip = tape ?: return@run
        val target = deck
        withContext(Dispatchers.IO) {
            usb.send(clip, target) { percent -> progress = percent }
        }
        message = when (target) {
            Destination.SELECTED -> "Playing on the selected FM-1 tape."
            else -> "Playing on tape ${target.suffix}."
        }
    }

    fun stop() {
        if (task == Task.RECORD) stopMic = true else work?.cancel()
    }
}
