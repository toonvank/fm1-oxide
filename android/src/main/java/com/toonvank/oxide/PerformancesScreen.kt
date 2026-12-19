// SPDX-License-Identifier: GPL-3.0-only
@file:OptIn(androidx.compose.material3.ExperimentalMaterial3ExpressiveApi::class)

package com.toonvank.oxide

import android.Manifest
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.filled.ArrowBack
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import java.text.DateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.sqrt

private fun clock(seconds: Int) = String.format(Locale.US, "%02d:%02d:%02d",
    seconds / 3600, seconds / 60 % 60, seconds % 60)

@Composable
internal fun CaptureControl(s: Studio) {
    val colors = MaterialTheme.colorScheme
    val permission = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { allowed ->
        if (allowed) s.startCapture()
        else s.error = "Android requires microphone permission for USB audio capture."
    }
    val levels = s.levels
    if (s.capturing && levels != null) {
        for ((channel, peak) in listOf("L" to levels.left, "R" to levels.right)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(channel, Modifier.width(22.dp), style = MaterialTheme.typography.labelLarge)
                LinearProgressIndicator(progress = { sqrt(peak) }, modifier = Modifier.weight(1f).height(10.dp),
                    color = if (peak >= .99f) colors.error else if (channel == "L") colors.primary else colors.secondary)
            }
        }
    }
    Button(onClick = {
        if (s.capturing) s.finishCapture()
        else permission.launch(Manifest.permission.RECORD_AUDIO)
    }, enabled = s.capturing || s.task == Task.IDLE || s.task == Task.MIX,
        shapes = ButtonDefaults.shapes(), modifier = Modifier.fillMaxWidth().height(54.dp),
        colors = ButtonDefaults.buttonColors(containerColor = colors.tertiaryContainer,
            contentColor = colors.onTertiaryContainer)) {
        Text(if (!s.capturing) "Record USB stereo"
            else if (levels == null) "Connecting · Cancel"
            else "Finish · ${clock(levels.seconds)} · ${levels.rate / 1000f} kHz", fontWeight = FontWeight.Bold)
    }
}

@Composable
internal fun PerformancesScreen(s: Studio) {
    val colors = MaterialTheme.colorScheme
    val idle = s.task == Task.IDLE && !s.capturing
    val export = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("audio/wav"),
        s::exportPerformance)
    var deleting by remember { mutableStateOf<Performance?>(null) }
    val date = remember { DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT) }
    BackHandler { if (s.capturing) s.finishCapture() else if (idle) s.closeLibrary() }
    Column(Modifier.safeDrawingPadding().padding(16.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Row(Modifier.widthIn(max = 540.dp).fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            IconButton(s::closeLibrary, enabled = idle) {
                Icon(Icons.AutoMirrored.Filled.ArrowBack, "Back to studio")
            }
            Text("Performances", style = MaterialTheme.typography.headlineMedium, fontWeight = FontWeight.Black)
        }
        Spacer(Modifier.height(12.dp))
        Column(Modifier.widthIn(max = 540.dp).fillMaxWidth().background(colors.secondaryContainer,
            RoundedCornerShape(28.dp)).padding(18.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("FM-1  ·  Stereo WAV", style = MaterialTheme.typography.titleLarge,
                fontWeight = FontWeight.Bold, color = colors.secondary)
            Text("Capture the full mix over USB, including effects. Keep OXIDE open. Leaving the app ends the recording.",
                style = MaterialTheme.typography.bodyMedium, color = colors.onSecondaryContainer)
            CaptureControl(s)
        }
        s.message?.let { Text(it, Modifier.padding(10.dp), color = colors.secondary) }
        if (s.task == Task.LIBRARY) LinearWavyProgressIndicator(modifier = Modifier.padding(10.dp))
        LazyColumn(Modifier.widthIn(max = 540.dp).fillMaxWidth(), contentPadding = PaddingValues(vertical = 12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)) {
            items(s.performances, key = { it.file.name }) { item ->
                val playing = s.playingWav == item
                Column(Modifier.fillMaxWidth().background(colors.surfaceContainer, RoundedCornerShape(24.dp))
                    .padding(14.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        FilledIconButton({ s.playPerformance(item) }, enabled = idle,
                            shape = MaterialShapes.Cookie9Sided.toShape(), modifier = Modifier.size(52.dp)) {
                            if (playing) Text("Stop") else Icon(Icons.Default.PlayArrow, "Play performance")
                        }
                        Column(Modifier.weight(1f).padding(start = 12.dp)) {
                            Text(date.format(Date(item.file.lastModified())), fontWeight = FontWeight.Bold)
                            Text("${clock(item.seconds)}  ·  ${item.rate / 1000f} kHz",
                                color = colors.primary, style = MaterialTheme.typography.bodyMedium)
                            if (playing) LinearProgressIndicator(
                                progress = { s.elapsed.toFloat() / item.seconds.coerceAtLeast(1) },
                                modifier = Modifier.fillMaxWidth().padding(top = 6.dp))
                        }
                    }
                    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                        TextButton({ s.cutPerformance(item) }, enabled = idle && item.seconds >= 1) { Text("Cut loop") }
                        TextButton({
                            s.exporting = item
                            export.launch(item.file.name)
                        }, enabled = idle) { Text("Export WAV") }
                        TextButton({ deleting = item }, enabled = idle) { Text("Delete") }
                    }
                }
            }
            item {
                Text("Recordings live on this phone. Export WAV to keep a copy outside the app. Cut loop sends a short section to the studio.",
                    Modifier.padding(12.dp), style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
            }
        }
    }
    deleting?.let { item ->
        AlertDialog(onDismissRequest = { deleting = null }, title = { Text("Delete performance?") },
            text = { Text("Remove the ${clock(item.seconds)} recording from this phone?") },
            dismissButton = { TextButton({ deleting = null }) { Text("Keep") } },
            confirmButton = { TextButton({ deleting = null; s.deletePerformance(item) }) {
                Text("Delete", color = colors.error)
            } })
    }
}
