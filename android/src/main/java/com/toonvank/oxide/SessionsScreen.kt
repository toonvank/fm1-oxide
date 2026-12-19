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
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.text.DateFormat
import java.util.Date

@Composable
internal fun SessionsScreen(s: Studio, connected: Boolean, onConnect: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val idle = s.task == Task.IDLE
    val transferring = s.task == Task.BACKUP || s.task == Task.RESTORE
    var saving by rememberSaveable { mutableStateOf(false) }
    var selected by rememberSaveable { mutableLongStateOf(-1L) }
    var action by rememberSaveable { mutableStateOf("") }
    val export = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument("application/octet-stream"), s::export)
    val date = remember { DateFormat.getDateTimeInstance(DateFormat.MEDIUM, DateFormat.SHORT) }
    BackHandler { if (idle) s.closeLibrary() }
    Column(Modifier.safeDrawingPadding().padding(18.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Row(Modifier.widthIn(max = 540.dp).fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            IconButton(s::closeLibrary, enabled = idle) {
                Icon(Icons.AutoMirrored.Filled.ArrowBack, "Back to studio")
            }
            Text("Sessions", Modifier.weight(1f), style = MaterialTheme.typography.headlineLarge,
                fontWeight = FontWeight.Black)
            Text("${s.sessions.size} saved", color = colors.secondary)
        }
        Spacer(Modifier.height(14.dp))
        Column(Modifier.widthIn(max = 540.dp).fillMaxWidth()
            .background(colors.primaryContainer, RoundedCornerShape(30.dp)).padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Text("Both tapes · One mix", style = MaterialTheme.typography.titleLarge,
                color = colors.primary, fontWeight = FontWeight.Bold)
            if (transferring) {
                Text(if (s.task == Task.RESTORE) "Restoring A + B. Keep USB connected."
                    else "Saving both decks to this phone…")
                LinearWavyProgressIndicator(progress = { s.progress / 100f }, modifier = Modifier.fillMaxWidth())
                if (s.task == Task.BACKUP) Button(s::stop, Modifier.fillMaxWidth()) {
                    Text("Cancel save · ${s.progress}%")
                } else Text("${s.progress}% · Recovery copy saved")
            } else {
                Text("Save A and B with their positions, wear, instruments and effects. Let both decks finish one lap first.",
                    style = MaterialTheme.typography.bodyMedium)
                Button(onClick = { if (connected) saving = true else onConnect() }, enabled = idle,
                    shapes = ButtonDefaults.shapes(), modifier = Modifier.fillMaxWidth().height(52.dp)) {
                    Text(if (connected) "Save session from FM-1" else "Connect FM-1 to save")
                }
            }
        }
        s.message?.let { Text(it, Modifier.padding(10.dp), color = colors.secondary) }
        LazyColumn(Modifier.widthIn(max = 540.dp).fillMaxWidth(), contentPadding = PaddingValues(vertical = 12.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)) {
            items(s.sessions, key = { it.id }) { item ->
                var menu by remember { mutableStateOf(false) }
                Column(Modifier.background(colors.surfaceContainer, RoundedCornerShape(24.dp)).padding(14.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f)) {
                            Text(item.name, style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.Bold,
                                maxLines = 1, overflow = TextOverflow.Ellipsis)
                            Text(date.format(Date(item.saved)), style = MaterialTheme.typography.bodySmall,
                                color = colors.onSurfaceVariant)
                        }
                        Box {
                            IconButton({ menu = true }, enabled = idle) {
                                Icon(Icons.Default.MoreVert, "Options for ${item.name}")
                            }
                            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                                DropdownMenuItem({ Text("Export .oxs") }, {
                                    menu = false
                                    s.exportId = item.id
                                    export.launch(item.name.replace('/', '_') + ".oxs")
                                })
                                listOf("Rename", "Delete").forEach { label ->
                                    DropdownMenuItem({ Text(label) }, { menu = false; selected = item.id; action = label })
                                }
                            }
                        }
                    }
                    Row(Modifier.padding(vertical = 10.dp), horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                        Text("A   ${seconds(item.a)}", color = colors.primary, fontWeight = FontWeight.Bold)
                        Text("B   ${seconds(item.b)}", color = colors.secondary, fontWeight = FontWeight.Bold)
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        FilledTonalButton({ s.inspect(item) }, Modifier.weight(1f), enabled = idle) { Text("View mix") }
                        Button({ if (!connected) onConnect() else { selected = item.id; action = "Restore" } },
                            Modifier.weight(1f), enabled = idle) { Text("Restore") }
                    }
                }
            }
            item {
                Text("Use Open file in the studio to import an .oxs session. Export a copy before uninstalling.",
                    Modifier.padding(10.dp), style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
            }
        }
    }
    if (saving) TakeNameDialog("Save session", date.format(Date()), "Save", { saving = false }, s::capture)
    s.sessions.find { it.id == selected }?.let { item ->
        if (action == "Rename") TakeNameDialog("Rename session", item.name, "Rename",
            { selected = -1 }) { s.renameSession(item, it) }
        else AlertDialog(onDismissRequest = { selected = -1 }, title = { Text("$action “${item.name}”?") },
            text = { Text(if (action == "Restore") "This replaces both FM-1 tapes and settings. A recovery copy will be saved here first. Keep USB connected until both decks are restored."
                else "This removes the session from this phone.") },
            dismissButton = { TextButton({ selected = -1 }) { Text("Cancel") } },
            confirmButton = { Button({
                selected = -1
                if (action == "Restore") s.restore(item) else s.deleteSession(item)
            }) { Text(action) } })
    }
}
