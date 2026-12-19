// SPDX-License-Identifier: GPL-3.0-only
@file:OptIn(androidx.compose.material3.ExperimentalMaterial3ExpressiveApi::class)

package com.toonvank.oxide

import android.Manifest
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.animation.animateContentSize
import androidx.compose.animation.core.*
import androidx.compose.foundation.*
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.automirrored.filled.Send
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.util.Locale
import kotlin.math.*

private val amber = Color(0xFFFFB568)
private val ink = Color(0xFF2C1808)
private val mint = Color(0xFFA0E9DA)
private val palette = darkColorScheme(
    primary = amber, onPrimary = ink, primaryContainer = Color(0xFF633B15), onPrimaryContainer = amber,
    secondary = mint, onSecondary = Color(0xFF00382F),
    secondaryContainer = Color(0xFF254842), onSecondaryContainer = Color(0xFFBDFAED),
    tertiaryContainer = Color(0xFF5F3034), onTertiaryContainer = Color(0xFFFFD1CD),
    background = Color(0xFF131312), surface = Color(0xFF131312),
    surfaceContainer = Color(0xFF232321), surfaceContainerHigh = Color(0xFF30302D),
    surfaceContainerHighest = Color(0xFF3B3935), onSurface = Color(0xFFF9F2E9),
    onSurfaceVariant = Color(0xFFCEC7BD)
)

class TapeActivity : ComponentActivity() {
    private val studio by viewModels<Studio>()

    @Suppress("DEPRECATION")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val bars = SystemBarStyle.dark(android.graphics.Color.TRANSPARENT)
        enableEdgeToEdge(statusBarStyle = bars, navigationBarStyle = bars)
        if (savedInstanceState == null && intent.action == Intent.ACTION_SEND)
            intent.getParcelableExtra<Uri>(Intent.EXTRA_STREAM)?.let(studio::open)
        setContent {
            DisposableEffect(studio.task, studio.capturing) {
                val flag = WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
                if (studio.task != Task.IDLE || studio.capturing) window.addFlags(flag)
                onDispose { window.clearFlags(flag) }
            }
            MaterialExpressiveTheme(colorScheme = palette) {
                StudioScreen(studio)
            }
        }
    }

    override fun onStop() {
        if (!isChangingConfigurations) {
            studio.stopPreview()
            if (studio.capturing) studio.finishCapture()
            if (studio.task == Task.RECORD) studio.stop()
            if (studio.task == Task.MIX) studio.closeMixer()
        }
        super.onStop()
    }
}

internal fun seconds(ms: Int) = String.format(Locale.US, "%.1f s", ms / 1000f)

@Composable
private fun StudioScreen(s: Studio) {
    val count by s.usb.count.collectAsState(0)
    val idle = s.task == Task.IDLE && !s.capturing
    val connected = count == 1
    var help by rememberSaveable { mutableStateOf(false) }
    var record by rememberSaveable { mutableStateOf(false) }
    var saving by rememberSaveable { mutableStateOf(false) }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { it?.let(s::open) }
    val permission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { allowed ->
        if (allowed) s.record() else s.error = "Allow microphone access to record. Files work without it."
    }
    val status = when {
        count < 0 -> "No MIDI support"
        count == 0 -> "USB offline"
        connected -> "FM-1 connected"
        else -> "Multiple FM-1s"
    }
    Surface(Modifier.fillMaxSize()) {
        when (s.page) {
            Page.LIBRARY -> return@Surface LibraryScreen(s, connected, onConnect = { help = true })
            Page.SESSIONS -> return@Surface SessionsScreen(s, connected, onConnect = { help = true })
            Page.MIXER -> return@Surface MixerScreen(s, connected, onConnect = { help = true })
            Page.PERFORMANCES -> return@Surface PerformancesScreen(s)
            Page.STUDIO -> Unit
        }
        Column(Modifier.safeDrawingPadding().verticalScroll(rememberScrollState())
            .padding(horizontal = 18.dp, vertical = 14.dp), horizontalAlignment = Alignment.CenterHorizontally) {
            Column(Modifier.widthIn(max = 540.dp).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Column(Modifier.weight(1f)) {
                        Text("OXIDE", fontSize = 34.sp, fontWeight = FontWeight.Black, letterSpacing = 0.6.sp)
                        Text("TAPE STUDIO", style = MaterialTheme.typography.labelMedium,
                            color = amber, letterSpacing = 2.sp)
                    }
                    Surface(onClick = { help = true }, shape = CircleShape,
                        color = if (connected) palette.secondaryContainer else palette.surfaceContainerHigh) {
                        Row(Modifier.padding(14.dp, 11.dp), verticalAlignment = Alignment.CenterVertically) {
                            Box(Modifier.size(9.dp).background(if (connected) mint else amber, CircleShape))
                            Spacer(Modifier.width(8.dp))
                            Text(status, style = MaterialTheme.typography.labelLarge)
                        }
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    listOf("Library", "Sessions", "Live mixer").forEachIndexed { index, label ->
                        FilledTonalButton(onClick = {
                            when (index) {
                                0 -> s.showLibrary()
                                1 -> s.showSessions()
                                else -> if (connected) s.liveMixer() else help = true
                            }
                        }, enabled = idle, contentPadding = PaddingValues(horizontal = 4.dp),
                            modifier = Modifier.weight(1f).height(48.dp),
                            shape = when (index) {
                                0 -> RoundedCornerShape(24.dp, 8.dp, 8.dp, 24.dp)
                                1 -> RoundedCornerShape(8.dp)
                                else -> RoundedCornerShape(8.dp, 24.dp, 24.dp, 8.dp)
                            }) { Text(label) }
                    }
                }
                Player(s) { saving = true }
                s.message?.let { Text(it, color = mint, modifier = Modifier.padding(horizontal = 8.dp)) }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Button(onClick = { s.stopPreview(); picker.launch(arrayOf("*/*")) },
                        shapes = ButtonDefaults.shapes(), modifier = Modifier.weight(1f).height(56.dp),
                        enabled = idle, colors = ButtonDefaults.buttonColors(
                            containerColor = palette.secondaryContainer, contentColor = palette.onSecondaryContainer)) {
                        Icon(painterResource(R.drawable.folder), null)
                        Spacer(Modifier.width(8.dp))
                        Text("Open file")
                    }
                    Button(onClick = { s.stopPreview(); record = true }, shapes = ButtonDefaults.shapes(),
                        modifier = Modifier.weight(1f).height(56.dp), enabled = idle,
                        colors = ButtonDefaults.buttonColors(containerColor = palette.tertiaryContainer,
                            contentColor = palette.onTertiaryContainer)) {
                        Icon(painterResource(R.drawable.microphone), null)
                        Spacer(Modifier.width(8.dp))
                        Text("Record")
                    }
                }
                if (s.source != null) TrimCard(s)
                Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(28.dp))
                    .background(palette.surfaceContainer).padding(18.dp).animateContentSize(),
                    verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Text("Destination", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                    Row(horizontalArrangement = Arrangement.spacedBy(ButtonGroupDefaults.ConnectedSpaceBetween)) {
                        Destination.entries.forEach { deck ->
                            ToggleButton(checked = s.deck == deck, onCheckedChange = {
                                s.deck = deck
                                s.message = null
                            }, enabled = idle, modifier = Modifier.weight(1f).height(52.dp),
                                contentPadding = PaddingValues(horizontal = 4.dp),
                                colors = ToggleButtonDefaults.toggleButtonColors(containerColor = palette.surfaceContainerHighest),
                                shapes = when (deck) {
                                    Destination.SELECTED -> ButtonGroupDefaults.connectedLeadingButtonShapes()
                                    Destination.A -> ButtonGroupDefaults.connectedMiddleButtonShapes()
                                    Destination.B -> ButtonGroupDefaults.connectedTrailingButtonShapes()
                                }) { Text(deck.label, fontWeight = FontWeight.SemiBold) }
                        }
                    }
                    Text(if (s.deck == Destination.SELECTED) "Replaces the selected tape. Use GLO + PLAY on the FM-1 to switch decks."
                        else "Replaces tape ${s.deck.suffix} only. Direct selection needs the newer OXIDE build.",
                        style = MaterialTheme.typography.bodyMedium, color = palette.onSurfaceVariant)
                }
                if (s.task == Task.SEND) {
                    LinearWavyProgressIndicator(progress = { s.progress / 100f }, modifier = Modifier.fillMaxWidth())
                    Button(s::stop, Modifier.fillMaxWidth().height(62.dp)) {
                        Text("Cancel transfer  ·  ${s.progress}%")
                    }
                } else {
                    Button(onClick = { if (connected) s.send() else help = true }, shapes = ButtonDefaults.shapes(),
                        enabled = idle && s.tape != null, modifier = Modifier.fillMaxWidth().height(62.dp)) {
                        Icon(Icons.AutoMirrored.Filled.Send, null)
                        Spacer(Modifier.width(12.dp))
                        Text(if (!connected) "Connect FM-1" else if (s.deck == Destination.SELECTED)
                            "Send to selected tape" else "Send to tape ${s.deck.suffix}",
                            style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
                    }
                }
            }
        }
    }
    if (saving) TakeNameDialog("Save take", s.title.substringBeforeLast('.'), "Save",
        onDismiss = { saving = false }, onConfirm = s::save)
    if (help) AlertDialog(onDismissRequest = { help = false }, title = { Text("USB MIDI") },
        text = { Text("Start OXIDE normally. Connect one FM-1 to a USB host and MIDI capable phone with a data cable or OTG adapter.\n\nOn v1.2.1, use On FM-1 and select the tape on the keyboard. Sessions and live mixing require the session firmware.") },
        confirmButton = { TextButton({ help = false }) { Text("Got it") } })
    if (record) AlertDialog(onDismissRequest = { record = false }, title = { Text("Record") },
        text = { Column {
            FilledTonalButton({ record = false; s.showPerformances() }, Modifier.fillMaxWidth()) {
                Text("USB performances")
            }
            Text("Capture the FM-1 stereo mix as a WAV.", Modifier.padding(vertical = 8.dp))
            HorizontalDivider(Modifier.padding(vertical = 12.dp))
            Text("Phone mic · ${seconds(s.micMs)}${if (s.micMs > 8000) "  ·  LP" else ""}")
            TimeSlider(s.micMs, 1000, 16000, true, "Record length", { s.micMs = it })
            Text("Finish early after one second, or let the timer stop the recording.")
        } }, dismissButton = { TextButton({ record = false }) { Text("Cancel") } },
        confirmButton = { Button({ record = false; permission.launch(Manifest.permission.RECORD_AUDIO) }) { Text("Record mic") } })
    s.error?.let { reason ->
        AlertDialog(onDismissRequest = { s.error = null }, title = { Text("Check your tape") },
            text = { Text(reason) }, confirmButton = { TextButton({ s.error = null }) { Text("OK") } })
    }
}

@Composable
private fun TimeSlider(value: Int, low: Int, high: Int, enabled: Boolean, label: String,
                       change: (Int) -> Unit, finish: () -> Unit = {}) {
    Slider(value.toFloat(), { change(((it / 100).roundToInt() * 100).coerceIn(low, high)) },
        Modifier.semantics { contentDescription = label }, enabled = enabled && high > low,
        valueRange = low.toFloat()..max(low + 1, high).toFloat(), onValueChangeFinished = finish)
}

@Composable
private fun TrimCard(s: Studio) {
    val idle = s.task == Task.IDLE
    val maxStart = if (s.durationMs == 0) 60000 else max(0, s.durationMs - 1000)
    val maxLength = if (s.durationMs == 0) 16000 else (s.durationMs - s.startMs).coerceIn(1000, 16000)
    Column(Modifier.fillMaxWidth().background(palette.surfaceContainer, RoundedCornerShape(24.dp))
        .padding(horizontal = 18.dp, vertical = 12.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Start   ${seconds(s.startMs)}", Modifier.weight(1f), style = MaterialTheme.typography.titleMedium)
            for (step in listOf(-100, 100)) {
                TextButton(onClick = {
                    s.trim((s.startMs + step).coerceIn(0, maxStart), s.lengthMs)
                    s.cut()
                }, enabled = idle && if (step < 0) s.startMs > 0 else s.startMs < maxStart) {
                    Text(if (step < 0) "−0.1" else "+0.1")
                }
            }
        }
        TimeSlider(s.startMs, 0, maxStart, idle, "Loop start", { s.trim(it, s.lengthMs) }, s::cut)
        Text("Length   ${seconds(s.lengthMs)}", style = MaterialTheme.typography.titleMedium)
        TimeSlider(s.lengthMs, 1000, maxLength, idle, "Loop length", { s.trim(s.startMs, it) }, s::cut)
    }
}

@Composable
private fun Player(s: Studio, onSave: () -> Unit) {
    val clip = s.tape
    val playing = s.playhead >= 0
    val recording = s.task == Task.RECORD
    val busy = s.task == Task.CUT || recording
    val label = when {
        s.task == Task.RECORD -> "Recording…"
        s.task == Task.CUT -> "Cutting loop…"
        else -> s.title
    }
    Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(34.dp)).background(amber).padding(20.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(Modifier.weight(1f)) {
                Text(if (recording) "MICROPHONE" else if (s.title == "First light") "DEMO LOOP" else "TAPE LOOP",
                    fontSize = 11.sp, color = ink, letterSpacing = 1.8.sp, fontWeight = FontWeight.Bold)
                Text(label, color = ink, maxLines = 1, overflow = TextOverflow.Ellipsis,
                    style = MaterialTheme.typography.headlineSmall, fontWeight = FontWeight.Bold)
            }
            Reels(playing)
        }
        Spacer(Modifier.height(12.dp))
        if (recording) {
            Box(Modifier.fillMaxWidth().height(82.dp), contentAlignment = Alignment.Center) {
                LinearWavyProgressIndicator(progress = { s.progress / 100f }, modifier = Modifier.fillMaxWidth(),
                    color = ink, trackColor = ink.copy(alpha = 0.22f))
            }
        } else Waveform(clip, s.playhead)
        Spacer(Modifier.height(12.dp))
        if (recording) {
            Button(s::stop, Modifier.height(64.dp).fillMaxWidth(),
                enabled = s.progress * s.micMs >= 100000,
                colors = ButtonDefaults.buttonColors(containerColor = ink, contentColor = amber)) {
                Text("Finish recording  ·  ${s.progress}%")
            }
            return@Column
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.size(64.dp).clip(if (playing) RoundedCornerShape(18.dp) else MaterialShapes.Cookie9Sided.toShape())
                .background(ink).clickable(enabled = clip != null && s.task == Task.IDLE,
                    onClickLabel = if (playing) "Stop" else "Preview loop", onClick = { s.preview() }),
                contentAlignment = Alignment.Center) {
                when {
                    busy -> LoadingIndicator(color = amber)
                    playing -> Box(Modifier.size(21.dp).background(amber, RoundedCornerShape(4.dp))
                        .semantics { contentDescription = "Stop" })
                    else -> Icon(Icons.Default.PlayArrow, "Preview loop", Modifier.size(36.dp), tint = amber)
                }
            }
            Spacer(Modifier.width(12.dp))
            Button(onSave, enabled = clip != null && s.task == Task.IDLE,
                contentPadding = PaddingValues(horizontal = 14.dp),
                colors = ButtonDefaults.buttonColors(containerColor = ink, contentColor = amber)) {
                Text("Save take")
            }
            Spacer(Modifier.weight(1f))
            if (clip != null && !busy) Text("${seconds((clip.seconds * 1000).roundToInt())}  ${if (clip.lp) "LP" else "SP"}",
                fontFamily = FontFamily.Monospace, fontSize = 15.sp, color = ink, fontWeight = FontWeight.Bold)
        }
    }
}

@Composable
private fun Reels(playing: Boolean) {
    val angle = remember { Animatable(0f) }
    LaunchedEffect(playing) {
        if (playing) while (true) {
            angle.animateTo(angle.value + 360, tween(4000, easing = LinearEasing))
        }
    }
    Canvas(Modifier.size(74.dp, 42.dp)) {
        val r = size.width * 0.226f
        drawLine(ink, Offset(r, center.y - r), Offset(size.width - r, center.y - r), 2.dp.toPx())
        repeat(2) { side ->
            val c = Offset(if (side == 0) r else size.width - r, center.y)
            drawCircle(ink, r, c, style = Stroke(2.dp.toPx()))
            drawCircle(ink, r * 0.25f, c)
            repeat(3) { i ->
                rotate(120 * i + angle.value, c) {
                    drawCircle(ink, r * 0.165f, c + Offset(0f, r * 0.58f))
                }
            }
        }
    }
}

@Composable
private fun Waveform(clip: Tape?, playhead: Float) {
    val bars = remember(clip) {
        val pcm = clip?.pcm
        FloatArray(86) { i ->
            var peak = 0
            if (pcm != null) for (j in i * pcm.size / 86 until (i + 1) * pcm.size / 86)
                peak = max(peak, abs(pcm[j].toInt()))
            peak.toFloat()
        }.also { values ->
            val max = values.max().coerceAtLeast(1f)
            for (i in values.indices) values[i] = sqrt(values[i] / max)
        }
    }
    Canvas(Modifier.fillMaxWidth().height(82.dp)) {
        val step = size.width / bars.size
        for (i in bars.indices) {
            val x = step * (i + .5f)
            val y = max(1.dp.toPx(), center.y * .94f * bars[i])
            drawLine(if (x < size.width * playhead) Color.White else ink, Offset(x, center.y - y),
                Offset(x, center.y + y), step * .7f, StrokeCap.Round)
        }
    }
}
