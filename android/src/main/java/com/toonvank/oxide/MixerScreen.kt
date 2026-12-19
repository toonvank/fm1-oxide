// SPDX-License-Identifier: GPL-3.0-only
@file:OptIn(androidx.compose.material3.ExperimentalMaterial3ExpressiveApi::class)

package com.toonvank.oxide

import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

private val voices = listOf("Piano", "", "", "Organ", "Tines", "Vibes", "Harp", "Music box",
    "Strings", "Choir", "Reeds", "Glass", "Cello", "Bowl", "Felt", "Broken")
private val sounds = listOf("Plain", "Basinski", "Hecker", "Eno", "Cathedral", "VHS",
    "Walkman", "Archive", "Underwater")
private val scores = listOf("Original", "Solitude", "Memory", "Canon", "Procession", "Suspension",
    "Stars", "Flood", "Fracture", "Stillness", "December", "Recall", "Dialogue")
private val feelings = listOf("Nostalgia", "Distance", "Fragility", "Loneliness")

@Composable
private fun Fader(s: Studio, index: Int, label: String, tint: Color, low: Int = 0, deck: String = "", step: Int = 1) {
    val value = s.mix?.get(index) ?: return
    val active = s.task == Task.MIX
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(label, Modifier.weight(1f), style = MaterialTheme.typography.labelLarge)
        Text("$value", color = tint, fontWeight = FontWeight.Bold)
    }
    Slider(value.toFloat(), { s.adjust(index, (it / step).roundToInt() * step) },
        Modifier.semantics { contentDescription = "$deck $label".trim() },
        enabled = active, valueRange = low.toFloat()..100f, steps = if (step == 1) 0 else (100 - low) / step - 1,
        colors = SliderDefaults.colors(thumbColor = tint, activeTrackColor = tint,
            disabledThumbColor = tint, disabledActiveTrackColor = tint.copy(alpha = .7f)))
}

@Composable
private fun MixChoice(s: Studio, key: Int, label: String, names: List<String>) {
    var menu by remember { mutableStateOf(false) }
    val value = s.mix?.get(key) ?: return
    val text = "$label · ${names.getOrNull(value) ?: "Unknown"}"
    if (s.task != Task.MIX) {
        Text(text, color = MaterialTheme.colorScheme.secondary, style = MaterialTheme.typography.titleMedium)
        return
    }
    Box {
        FilledTonalButton({ menu = true }, Modifier.fillMaxWidth(), enabled = s.task == Task.MIX,
            contentPadding = PaddingValues(horizontal = 8.dp)) {
            Text(text)
        }
        DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
            names.forEachIndexed { index, name ->
                if (name.isNotEmpty()) DropdownMenuItem({ Text(name) }, {
                    menu = false
                    s.adjust(key, index)
                })
            }
        }
    }
}

@Composable
internal fun MixerScreen(s: Studio, connected: Boolean, onConnect: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val mix = s.mix
    val active = s.task == Task.MIX
    var deck by rememberSaveable { mutableIntStateOf(0) }
    BackHandler { if (s.capturing) s.finishCapture() else s.closeMixer() }
    Column(Modifier.safeDrawingPadding().verticalScroll(rememberScrollState()).padding(16.dp),
        horizontalAlignment = Alignment.CenterHorizontally) {
        Column(Modifier.widthIn(max = 540.dp).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(10.dp)) panel@{
            Row(verticalAlignment = Alignment.CenterVertically) {
                IconButton(s::closeMixer, enabled = !s.capturing) { Icon(Icons.AutoMirrored.Filled.ArrowBack, "Back") }
                Text(if (s.savedMix != null) "Saved mix" else "Live mixer", Modifier.weight(1f),
                    style = MaterialTheme.typography.headlineLarge, fontWeight = FontWeight.Black)
                Text(if (s.savedMix != null) "Read only" else if (active) "USB MIDI" else "Offline",
                    color = colors.secondary, style = MaterialTheme.typography.labelLarge)
            }
            s.savedMix?.let { Text(it, color = colors.secondary, maxLines = 1, overflow = TextOverflow.Ellipsis) }
            if (s.savedMix == null && (mix != null || s.capturing)) {
                CaptureControl(s)
                s.message?.let { Text(it, color = colors.secondary) }
            }
            if (mix == null) {
                if (active) LoadingIndicator(Modifier.align(Alignment.CenterHorizontally))
                else Button({ if (connected) s.liveMixer() else onConnect() }, Modifier.fillMaxWidth(), enabled = !s.capturing) {
                    Text("Reconnect FM-1")
                }
                return@panel
            }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                repeat(2) { d ->
                    val base = 8 * d
                    val label = if (d == 0) "Tape A" else "Tape B"
                    val tint = if (d == 0) colors.primary else colors.secondary
                    Column(Modifier.weight(1f).background(colors.surfaceContainer, RoundedCornerShape(24.dp))
                        .padding(12.dp)) {
                        Text(label, style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Black,
                            color = tint)
                        Text(voices.getOrNull(mix[base + 6]) ?: "Unknown", color = colors.onSurfaceVariant)
                        Spacer(Modifier.height(12.dp))
                        Fader(s, base, "Level", tint, deck = label)
                        Fader(s, base + 1, "Pan", tint, -100, label)
                        val muted = mix[base + 2] == 1
                        val solo = mix[19] == d + 1
                        val running = mix[base + 7] == 1
                        if (!active) {
                            val status = when {
                                muted -> "Muted"
                                solo -> "Solo"
                                mix[19] != 0 -> "Silenced"
                                else -> "In mix"
                            }
                            Text(if (running) "Playing · $status" else "Stopped · $status",
                                color = tint, style = MaterialTheme.typography.labelLarge)
                        } else {
                            Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                                ToggleButton(muted, { s.adjust(base + 2, if (it) 1 else 0) }, Modifier.weight(1f),
                                    contentPadding = PaddingValues(0.dp),
                                    shapes = ButtonGroupDefaults.connectedLeadingButtonShapes()) { Text("Mute") }
                                ToggleButton(solo, { s.adjust(19, if (it) d + 1 else 0) }, Modifier.weight(1f),
                                    contentPadding = PaddingValues(0.dp),
                                    shapes = ButtonGroupDefaults.connectedTrailingButtonShapes()) { Text("Solo") }
                            }
                            TextButton({ s.adjust(base + 7, if (running) 0 else 1) }, Modifier.fillMaxWidth()) {
                                Text(if (running) "Stop" else "Play")
                            }
                        }
                    }
                }
            }
            Column(Modifier.fillMaxWidth().background(colors.surfaceContainer, RoundedCornerShape(24.dp)).padding(16.dp)) {
                Fader(s, 16, "Crossfade   A ↔ B", colors.secondary, -100)
                Row(horizontalArrangement = Arrangement.spacedBy(18.dp)) {
                    Column(Modifier.weight(1f)) { Fader(s, 17, "Dirt", colors.primary) }
                    Column(Modifier.weight(1f)) { Fader(s, 18, "Room", colors.secondary) }
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                repeat(2) { d ->
                    ToggleButton(deck == d, { deck = d }, Modifier.weight(1f),
                        shapes = if (d == 0) ButtonGroupDefaults.connectedLeadingButtonShapes()
                            else ButtonGroupDefaults.connectedTrailingButtonShapes()) {
                        Text(if (d == 0) "A · Sound" else "B · Sound")
                    }
                }
            }
            val base = deck * 8
            val tint = if (deck == 0) colors.primary else colors.secondary
            Column(Modifier.fillMaxWidth().background(colors.surfaceContainer, RoundedCornerShape(24.dp))
                .padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                MixChoice(s, base + 6, "Instrument", voices)
                val voice = mix[base + 6]
                if (voice in voices.indices) Fader(s, 20 + voice, "${voices[voice]} input · shared", tint)
                MixChoice(s, base + 5, "Personality", sounds)
                Fader(s, base + 3, "Wear", tint)
                Fader(s, base + 4, "Echo", tint)
            }
            if (mix.size == 46) {
                val first = 36 + deck * 5
                Column(Modifier.fillMaxWidth().background(colors.surfaceContainer, RoundedCornerShape(24.dp))
                    .padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text(if (deck == 0) "Feel · A" else "Feel · B", color = tint,
                        style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.Bold)
                    feelings.forEachIndexed { i, label -> Fader(s, first + i, label, tint, step = 10) }
                    MixChoice(s, first + 4, "Score", scores)
                    if (active) Text("Score changes apply to the next AUTO take. On the FM-1, select this deck, enable AUTO and tap SEQ to replace its loop at the wrap.",
                        color = colors.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
                }
            }
            if (active) Text("Changes are live. Press SAVE on the FM-1 to keep the panel settings.",
                color = colors.onSurfaceVariant, style = MaterialTheme.typography.bodyMedium)
        }
    }
}
