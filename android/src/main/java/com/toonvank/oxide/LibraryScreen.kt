// SPDX-License-Identifier: GPL-3.0-only
@file:OptIn(androidx.compose.material3.ExperimentalMaterial3ExpressiveApi::class)

package com.toonvank.oxide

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
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.text.DateFormat
import java.util.Date

@Composable
internal fun TakeNameDialog(title: String, initial: String, action: String,
                            onDismiss: () -> Unit, onConfirm: (String) -> Unit) {
    var name by rememberSaveable { mutableStateOf(initial.take(64)) }
    AlertDialog(onDismissRequest = onDismiss, title = { Text(title) }, text = {
        OutlinedTextField(name, { name = it.take(64) }, singleLine = true, label = { Text("Tape name") })
    }, dismissButton = { TextButton(onDismiss) { Text("Cancel") } },
        confirmButton = {
            Button({ onConfirm(name.trim()); onDismiss() }, enabled = name.isNotBlank()) { Text(action) }
        })
}

@Composable
internal fun LibraryScreen(s: Studio, connected: Boolean, onConnect: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val idle = s.task == Task.IDLE
    var receive by rememberSaveable { mutableStateOf(false) }
    var renameId by rememberSaveable { mutableStateOf<Long?>(null) }
    var deleteId by rememberSaveable { mutableStateOf<Long?>(null) }
    val export = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument("application/octet-stream"), s::export)
    val date = remember { DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT) }
    BackHandler { if (idle) s.closeLibrary() else if (s.task == Task.RECEIVE) s.stop() }

    Column(Modifier.safeDrawingPadding().padding(horizontal = 18.dp, vertical = 14.dp),
        horizontalAlignment = Alignment.CenterHorizontally) {
        Row(Modifier.widthIn(max = 540.dp).fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            IconButton(s::closeLibrary, enabled = idle) {
                Icon(Icons.AutoMirrored.Filled.ArrowBack, "Back to studio")
            }
            Text("Library", Modifier.weight(1f), style = MaterialTheme.typography.headlineLarge,
                fontWeight = FontWeight.Black)
            Text("${s.takes.size} saved", color = colors.secondary, style = MaterialTheme.typography.labelLarge)
        }
        Spacer(Modifier.height(14.dp))
        LazyColumn(Modifier.widthIn(max = 540.dp).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            item {
                Column(Modifier.fillMaxWidth().background(colors.secondaryContainer, RoundedCornerShape(30.dp))
                    .padding(18.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Text("Keep a tape", style = MaterialTheme.typography.titleLarge,
                        color = colors.onSecondaryContainer, fontWeight = FontWeight.Bold)
                    Text("Select a deck with GLO + PLAY on the FM-1. Let it play one lap, then save a copy here.",
                        color = colors.onSecondaryContainer, style = MaterialTheme.typography.bodyMedium)
                    if (s.task == Task.RECEIVE) {
                        LinearWavyProgressIndicator(progress = { s.progress / 100f }, modifier = Modifier.fillMaxWidth())
                        Button(s::stop, Modifier.fillMaxWidth().height(52.dp)) {
                            Text("Cancel read  ·  ${s.progress}%")
                        }
                    } else {
                        Button(onClick = { if (connected) receive = true else onConnect() },
                            shapes = ButtonDefaults.shapes(), enabled = idle,
                            modifier = Modifier.fillMaxWidth().height(52.dp),
                            colors = ButtonDefaults.buttonColors(containerColor = colors.secondary,
                                contentColor = colors.onSecondary)) {
                            Text(if (connected) "Get tape from FM-1" else "Connect FM-1 to read")
                        }
                    }
                }
            }
            s.message?.let { item { Text(it, Modifier.padding(8.dp), color = colors.secondary) } }
            if (s.takes.isEmpty()) item {
                Text("Your library is empty. Use Save take in the studio to keep a recording or a cut here.",
                    Modifier.padding(16.dp), color = colors.onSurfaceVariant)
            }
            items(s.takes, key = { it.id }) { take ->
                val playing = s.previewId == take.id
                var menu by remember { mutableStateOf(false) }
                Surface(onClick = { s.openTake(take) }, enabled = idle, shape = RoundedCornerShape(24.dp),
                    color = if (playing) colors.primaryContainer else colors.surfaceContainer) {
                    Row(Modifier.padding(10.dp), verticalAlignment = Alignment.CenterVertically) {
                        FilledIconButton(onClick = { s.preview(take) }, enabled = idle,
                            shape = if (playing) RoundedCornerShape(14.dp) else MaterialShapes.Cookie9Sided.toShape(),
                            modifier = Modifier.size(52.dp)) {
                            if (playing) Box(Modifier.size(16.dp).background(colors.onPrimary, RoundedCornerShape(3.dp))
                                .semantics { contentDescription = "Stop preview" })
                            else Icon(Icons.Default.PlayArrow, "Preview ${take.name}")
                        }
                        Column(Modifier.weight(1f).padding(horizontal = 12.dp)) {
                            Text(take.name, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold,
                                maxLines = 1, overflow = TextOverflow.Ellipsis)
                            Text("${seconds(take.millis)}  ·  ${if (take.lp) "LP" else "SP"}",
                                style = MaterialTheme.typography.labelLarge, color = colors.primary)
                            Text(date.format(Date(take.saved)), style = MaterialTheme.typography.bodySmall,
                                color = colors.onSurfaceVariant)
                            if (playing) LinearProgressIndicator(progress = { s.playhead.coerceAtLeast(0f) },
                                modifier = Modifier.fillMaxWidth().padding(top = 6.dp))
                        }
                        Box {
                            IconButton({ menu = true }, enabled = idle) {
                                Icon(Icons.Default.MoreVert, "Options for ${take.name}")
                            }
                            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                                DropdownMenuItem({ Text("Open in studio") }, { menu = false; s.openTake(take) })
                                DropdownMenuItem({ Text("Rename") }, { menu = false; renameId = take.id })
                                DropdownMenuItem({ Text("Export .oxt") }, {
                                    menu = false
                                    s.exportId = take.id
                                    export.launch(take.name.replace('/', '_') + ".oxt")
                                })
                                DropdownMenuItem({ Text("Delete", color = colors.error) },
                                    { menu = false; deleteId = take.id })
                            }
                        }
                    }
                }
            }
            if (s.takes.isNotEmpty()) item {
                Text("Tap a name to open it in the studio. Export a copy before uninstalling the app.",
                    Modifier.padding(12.dp), style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
            }
        }
    }
    if (receive) TakeNameDialog("Get tape from FM-1", "FM-1 · ${date.format(Date())}", "Read tape",
        onDismiss = { receive = false }, onConfirm = s::receive)
    s.takes.find { it.id == renameId }?.let { take ->
        TakeNameDialog("Rename take", take.name, "Rename", { renameId = null }) { s.rename(take, it) }
    }
    s.takes.find { it.id == deleteId }?.let { take ->
        AlertDialog(onDismissRequest = { deleteId = null }, title = { Text("Delete “${take.name}”?") },
            text = { Text("This removes the saved copy from this phone. The tape on the FM-1 is unaffected.") },
            dismissButton = { TextButton({ deleteId = null }) { Text("Keep") } },
            confirmButton = { TextButton({ deleteId = null; s.delete(take) }) { Text("Delete", color = colors.error) } })
    }
}
