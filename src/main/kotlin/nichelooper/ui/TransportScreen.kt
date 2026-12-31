package nichelooper.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.util.Locale
import nichelooper.audio.AudioEngine
import nichelooper.audio.LooperState
import nichelooper.audio.SavedLoop
import nichelooper.platform.Platform
import kotlin.math.roundToInt

private val RecordRed = Color(0xFFE53935)
private val OverdubOrange = Color(0xFFFB8C00)
private val PlayGreen = Color(0xFF43A047)

private val AutoLoopBarChoices = listOf(1, 2, 4, 6, 8, 12, 16, 24, 32)
private val ChainActions = listOf(KeyAction.CHAIN_1, KeyAction.CHAIN_2, KeyAction.CHAIN_3)

private fun framesPerBeat(sampleRate: Int, bpm: Int): Int =
    if (sampleRate > 0 && bpm > 0) sampleRate * 60 / bpm else 0

/** Beats per bar of the selected meter, straight from the engine's table. */
private fun TransportUiState.beatsPerBar(): Int = rhythm.beatsPerBar(timeSignature)

@Composable
fun TransportScreen(viewModel: TransportViewModel) {
    val state by viewModel.uiState.collectAsState()
    val focusManager = LocalFocusManager.current
    LaunchedEffect(state.focusClearRequest) {
        if (state.focusClearRequest > 0) {
            focusManager.clearFocus()
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Row(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "NicheLooper",
                    style = MaterialTheme.typography.headlineSmall,
                    fontWeight = FontWeight.Bold,
                )
                Surface(
                    shape = RoundedCornerShape(6.dp),
                    color = MaterialTheme.colorScheme.primaryContainer,
                ) {
                    Text(
                        text = "v1.4",
                        modifier = Modifier.padding(horizontal = 8.dp, vertical = 2.dp),
                        style = MaterialTheme.typography.labelSmall,
                        fontWeight = FontWeight.Bold,
                        color = MaterialTheme.colorScheme.primary,
                    )
                }
            }
            Row(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                OutlinedButton(onClick = viewModel::openThemeDialog) {
                    Text("Farben")
                }
                KeyBindingsButton(
                    state = state,
                    onCapture = viewModel::setCapturingKeyFor,
                    onAssign = viewModel::assignKey,
                    onReset = viewModel::resetKeyBindings,
                )
                PresetMenu(
                    state = state,
                    onSave = viewModel::savePreset,
                    onLoad = viewModel::loadPreset,
                    onDelete = viewModel::deletePreset,
                    onRefresh = viewModel::refreshPresets,
                    onTextFieldFocused = viewModel::setTextFieldFocused,
                )
            }
        }

        if (state.commandMode) {
            CommandBanner()
        }

        ErrorCard(state = state, onRetry = viewModel::startEngine)

        DeviceCard(
            state = state,
            onSelectInput = viewModel::selectInputDevice,
            onSelectOutput = if (Platform.isMac) viewModel::toggleOutputDevice else viewModel::selectOutputDevice,
            onLatency = viewModel::setLatencyMs,
            onLatencyDone = viewModel::saveLatencies,
            onVolume = viewModel::setOutputVolume,
            onVolumeDone = viewModel::saveVolumes,
            onStart = viewModel::startEngine,
            onStop = viewModel::stopEngineByUser,
        )

        ChainsCard(
            state = state,
            onSelectChain = viewModel::setActiveChain,
            onAddPlugin = viewModel::addPluginToChain,
            onAddPluginFromPath = viewModel::addPluginFromPath,
            onRemovePlugin = viewModel::removePluginFromChain,
            onMovePluginUp = viewModel::movePluginUp,
            onOpenEditor = viewModel::openPluginEditor,
        )

        LoopIndicator(state = state)

        RecordButton(
            state = state,
            onClick = viewModel::recordButton,
        )

        val recStopKey = state.keyBindings.keyFor(KeyAction.REC_STOP)
        if (recStopKey != null) {
            Text(
                text = "Stop / Record: ${KeyBindings.keyLabel(recStopKey)}",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }

        Row(
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            LoopMode.entries.forEach { mode ->
                FilterChip(
                    selected = state.loopMode == mode,
                    onClick = { viewModel.setLoopMode(mode) },
                    label = { Text(mode.title) },
                )
            }
            Text(
                "Ctrl+B L",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        if (state.loopMode == LoopMode.ONE_SHOT) {
            Text(
                "Mikro wird nur aufgenommen, nicht mitgehört — keine Rückkopplung über die Lautsprecher.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center,
            )
        }

        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            val hasLoop = state.loopLengthFrames > 0
            val enabled = state.engineRunning

            OutlinedButton(
                onClick = viewModel::play,
                enabled = enabled && hasLoop && state.looperState == LooperState.STOPPED,
            ) { Text("PLAY") }

            OutlinedButton(
                onClick = viewModel::stopLoop,
                enabled = enabled && state.looperState in setOf(
                    LooperState.RECORDING, LooperState.PLAYING, LooperState.OVERDUBBING,
                    LooperState.COUNT_IN,
                ),
            ) { Text("STOP") }

            Button(
                onClick = viewModel::toggleOverdub,
                enabled = enabled && hasLoop,
                colors = ButtonDefaults.buttonColors(
                    containerColor = if (state.looperState == LooperState.OVERDUBBING) {
                        OverdubOrange
                    } else {
                        MaterialTheme.colorScheme.secondaryContainer
                    },
                    contentColor = if (state.looperState == LooperState.OVERDUBBING) {
                        Color.White
                    } else {
                        MaterialTheme.colorScheme.onSecondaryContainer
                    },
                ),
            ) { Text("OVERDUB") }

            // Takes the last overdub out of the loop, or puts it back.
            val undoKey = state.keyBindings.shortLabelFor(KeyAction.UNDO)
            OutlinedButton(
                onClick = viewModel::undo,
                enabled = enabled && state.canUndo,
            ) { Text((if (state.undone) "REDO" else "UNDO") + (undoKey?.let { " ($it)" } ?: "")) }

            // Silences the loop; it keeps running underneath, so unmuting lands in time.
            val loopMuteKey = state.keyBindings.shortLabelFor(KeyAction.LOOP_MUTE)
            FilterChip(
                selected = state.loopMuted,
                onClick = viewModel::toggleLoopMute,
                label = { Text(if (loopMuteKey != null) "MUTE ($loopMuteKey)" else "MUTE") },
            )
        }

        // Drums the mic heard from the speakers: in the loop or gated out. The
        // filtered version is built right after a one-shot take closes.
        if (state.loopMode == LoopMode.ONE_SHOT || state.drumFilterReady) {
            val filterKey = state.keyBindings.shortLabelFor(KeyAction.DRUM_FILTER)
            val keyHint = if (filterKey != null) " ($filterKey)" else ""
            FilterChip(
                selected = state.drumFilterOn,
                onClick = viewModel::toggleDrumFilter,
                label = {
                    Text(
                        when {
                            !state.drumFilterReady -> "Drum-Filter$keyHint — nach der Aufnahme"
                            state.drumFilterOn -> "Drums rausgefiltert$keyHint"
                            else -> "Drums im Loop$keyHint"
                        },
                    )
                },
            )
        }

        var showLoopPicker by remember { mutableStateOf(false) }

        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            OutlinedButton(
                onClick = viewModel::clear,
                enabled = state.engineRunning &&
                    (state.loopLengthFrames > 0 || state.looperState == LooperState.RECORDING),
            ) { Text("CLEAR") }

            Button(
                onClick = viewModel::saveLoop,
                enabled = state.loopLengthFrames > 0 && !state.saving,
            ) { Text(if (state.saving) "SAVING…" else "SAVE") }

            OutlinedButton(
                onClick = {
                    viewModel.refreshSavedLoops()
                    showLoopPicker = true
                },
                enabled = state.engineRunning && !state.loadingLoop,
            ) { Text(if (state.loadingLoop) "LOADING…" else "LOAD") }
        }

        if (showLoopPicker) {
            LoopPickerDialog(
                loops = state.savedLoops,
                onPick = { loop ->
                    showLoopPicker = false
                    viewModel.loadSavedLoop(loop)
                },
                onDismiss = { showLoopPicker = false },
            )
        }

        state.saveMessage?.let { message ->
            Text(
                text = message,
                style = MaterialTheme.typography.bodySmall,
                color = if (message.startsWith("Saved") || message.startsWith("Loaded") ||
                    message.startsWith("Drum-Filter bereit") ||
                    message.startsWith("Preset gespeichert") || message.startsWith("Preset geladen")) {
                    PlayGreen
                } else {
                    MaterialTheme.colorScheme.error
                },
                textAlign = TextAlign.Center,
            )
        }

        if (state.themeDialogOpen) {
            ThemeSettingsDialog(
                theme = state.theme,
                onUpdateTheme = viewModel::updateTheme,
                onTextFieldFocused = viewModel::setTextFieldFocused,
                onDismiss = viewModel::closeThemeDialog,
            )
        }

        if (state.bpmKeysDialogOpen) {
            BpmKeysDialog(
                state = state,
                onCapture = viewModel::setCapturingBpmKey,
                onPut = viewModel::putBpmKey,
                onRemove = viewModel::removeBpmKey,
                onTextFieldFocused = viewModel::setTextFieldFocused,
                onDismiss = viewModel::closeBpmKeysDialog,
            )
        }

        BarSequencerCard(
            state = state,
            onSelectStep = viewModel::selectArrangementStep,
            onToggleCell = viewModel::toggleArrangementCell,
            onPaintCell = viewModel::paintArrangementCell,
            onClearStep = viewModel::clearArrangementStep,
            onSetLength = viewModel::setArrangementLength,
            onMoveStep = viewModel::moveSelectedStep,
            onDuplicateStep = viewModel::duplicateSelectedStep,
            onReset = viewModel::resetArrangement,
            onNumericFieldFocused = viewModel::setNumericFieldFocused,
        )

        LoopFxCard(
            state = state,
            onToggleEnabled = viewModel::setLoopFxEnabled,
            onMix = viewModel::setLoopFxMix,
            onAddPlugin = viewModel::addLoopFxPlugin,
            onAddPluginFromPath = viewModel::addLoopFxPluginFromPath,
            onRemovePlugin = viewModel::removeLoopFxPlugin,
            onMovePluginUp = viewModel::moveLoopFxPluginUp,
            onOpenEditor = viewModel::openLoopFxPluginEditor,
        )

        RhythmCard(
            state = state,
            onBpm = viewModel::setBpm,
            onOpenBpmKeys = viewModel::openBpmKeysDialog,
            onMetronome = viewModel::setMetronome,
            onCountIn = viewModel::setCountIn,
            onCountInBars = viewModel::setCountInBars,
            onDrums = viewModel::setDrums,
            onToggleMute = viewModel::toggleDrumsMute,
            onTimeSignature = viewModel::setTimeSignature,
            onGroove = viewModel::setGroove,
            onAutoLoop = viewModel::setAutoLoop,
            onAutoLoopBars = viewModel::setAutoLoopBars,
            onVolume = viewModel::setRhythmVolume,
            onNumericFieldFocused = viewModel::setNumericFieldFocused,
        )

        StudioCard {
            Column(
                modifier = Modifier.padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                LevelMeter(label = "In", peak = state.inputPeak)
                LevelMeter(label = "FX", peak = state.fxPeak)
                LevelMeter(label = "Out", peak = state.outputPeak)

                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    val oneShot = state.loopMode == LoopMode.ONE_SHOT
                    Column {
                        Text("Monitor input", style = MaterialTheme.typography.bodyLarge)
                        if (oneShot) {
                            Text(
                                "Aus im Einmal-Modus",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    }
                    Switch(
                        checked = state.monitorEnabled && !oneShot,
                        onCheckedChange = viewModel::setMonitor,
                        enabled = state.engineRunning && !oneShot,
                    )
                }

                GainSlider(
                    label = "Input gain",
                    value = state.inputGain,
                    enabled = state.engineRunning,
                    onValueChange = viewModel::setInputGain,
                )
                GainSlider(
                    label = "Output gain",
                    value = state.outputGain,
                    enabled = state.engineRunning,
                    onValueChange = viewModel::setOutputGain,
                )
                GainSlider(
                    label = "Loop volume",
                    value = state.loopVolume,
                    enabled = state.engineRunning,
                    onValueChange = viewModel::setLoopVolume,
                    valueRange = 0f..2f,
                )
            }
        }
    }
}

@Composable
private fun ErrorCard(state: TransportUiState, onRetry: () -> Unit) {
    val error = state.errorMessage ?: return
    Card(
        modifier = Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(
            containerColor = MaterialTheme.colorScheme.errorContainer,
        ),
    ) {
        Column(modifier = Modifier.padding(16.dp)) {
            Text(
                text = error,
                color = MaterialTheme.colorScheme.onErrorContainer,
                style = MaterialTheme.typography.bodyMedium,
            )
            if (!state.engineRunning) {
                TextButton(onClick = onRetry) { Text("Retry") }
            }
        }
    }
}

@Composable
private fun DeviceCard(
    state: TransportUiState,
    onSelectInput: (String) -> Unit,
    onSelectOutput: (String) -> Unit,
    onLatency: (String, Int) -> Unit,
    onLatencyDone: () -> Unit,
    onVolume: (String, Int) -> Unit,
    onVolumeDone: () -> Unit,
    onStart: () -> Unit,
    onStop: () -> Unit,
) {
    StudioCard {
        Column(
            modifier = Modifier.padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                Spacer(
                    modifier = Modifier
                        .size(12.dp)
                        .background(
                            color = when {
                                state.engineRunning -> PlayGreen
                                state.inputDevices.isNotEmpty() -> OverdubOrange
                                else -> MaterialTheme.colorScheme.outline
                            },
                            shape = CircleShape,
                        ),
                )
                Text(
                    text = if (state.engineRunning) {
                        "${state.sampleRate} Hz · burst ${state.framesPerBurst} frames"
                    } else if (state.inputDevices.isEmpty()) {
                        "Looking for audio devices…"
                    } else {
                        "Engine stopped"
                    },
                    style = MaterialTheme.typography.bodyLarge,
                    fontWeight = FontWeight.Medium,
                )
            }

            DeviceSelector(
                label = "Input",
                devices = state.inputDevices,
                selected = listOfNotNull(state.selectedInput),
                onSelect = onSelectInput,
            )
            if (state.inputSilent) {
                Text(
                    if (Platform.isMac) {
                        "Vom Eingang kommt nur Stille. Nach einem Update hält macOS ihn oft zurück: App beenden, " +
                            "im Terminal „tccutil reset Microphone com.example.nichelooper“ ausführen, App öffnen " +
                            "und die Frage nach dem Mikrofon erlauben."
                    } else {
                        "Vom Eingang kommt nur Stille."
                    },
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.error,
                )
            }
            DeviceSelector(
                label = "Output",
                devices = state.outputDevices,
                selected = state.selectedOutputs,
                onSelect = onSelectOutput,
                several = Platform.isMac,
            )
            if (state.outputStatus.isNotEmpty()) {
                Text(
                    state.outputStatus,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            val speakers = state.selectedOutputs.filter { it != AudioEngine.PHONES_OUTPUT }
            val several = state.selectedOutputs.size > 1
            state.selectedOutputs.forEach { name ->
                if (several) {
                    Text(name, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Medium)
                }
                val percent = state.volumePercent(name)
                OutputSlider(
                    "Lautstärke", percent, "$percent %", 200,
                    onChange = { onVolume(name, it) },
                    onDone = onVolumeDone,
                )
                if (name in speakers) {
                    val ms = state.latencyMs(name)
                    OutputSlider(
                        "Latenzausgleich", ms, if (several && ms == 0) "auto" else "$ms ms", 400,
                        onChange = { onLatency(name, it) },
                        onDone = onLatencyDone,
                    )
                }
            }
            if (speakers.isNotEmpty()) {
                Text(
                    if (several) {
                        "Der Loop wartet auf den langsamsten Lautsprecher. Klingt einer trotzdem später, hier seine " +
                            "Verzögerung einstellen."
                    } else {
                        "Für Bluetooth-Boxen: so viel später hörst du den Ton. Overdubs rücken um diesen Wert nach vorn."
                    },
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }

            if (state.engineRunning) {
                OutlinedButton(
                    onClick = onStop,
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("STOP ENGINE") }
            } else {
                Button(
                    onClick = onStart,
                    enabled = state.inputDevices.isNotEmpty() && state.outputDevices.isNotEmpty(),
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("START ENGINE") }
            }
        }
    }
}

@Composable
private fun OutputSlider(
    label: String,
    value: Int,
    text: String,
    max: Int,
    onChange: (Int) -> Unit,
    onDone: () -> Unit,
) {
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text(label, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.width(120.dp))
        Slider(
            value = value.toFloat(),
            onValueChange = { onChange((it / 5f).roundToInt() * 5) },
            onValueChangeFinished = onDone,
            valueRange = 0f..max.toFloat(),
            modifier = Modifier.weight(1f),
        )
        Text(
            text,
            style = MaterialTheme.typography.bodyMedium,
            textAlign = TextAlign.End,
            modifier = Modifier.width(56.dp),
        )
    }
}

@Composable
private fun DeviceSelector(
    label: String,
    devices: List<String>,
    selected: List<String>,
    onSelect: (String) -> Unit,
    several: Boolean = false,  // the menu stays open and the entries get boxes to tick
) {
    var expanded by remember { mutableStateOf(false) }
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text(
            label,
            style = MaterialTheme.typography.bodyMedium,
            modifier = Modifier.width(56.dp),
        )
        Box(modifier = Modifier.weight(1f)) {
            OutlinedButton(
                onClick = { expanded = true },
                enabled = devices.isNotEmpty(),
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text(
                    selected.joinToString(" + ").ifEmpty { "—" },
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            DropdownMenu(
                expanded = expanded,
                onDismissRequest = { expanded = false },
            ) {
                devices.forEach { name ->
                    DropdownMenuItem(
                        text = { Text(name) },
                        leadingIcon = if (several) {
                            { Checkbox(checked = name in selected, onCheckedChange = null) }
                        } else {
                            null
                        },
                        onClick = {
                            if (!several) expanded = false
                            onSelect(name)
                        },
                    )
                }
            }
        }
    }
}

@Composable
private fun ChainsCard(
    state: TransportUiState,
    onSelectChain: (Int) -> Unit,
    onAddPlugin: (Int) -> Unit,
    onAddPluginFromPath: (String) -> Unit,
    onRemovePlugin: (Int) -> Unit,
    onMovePluginUp: (Int) -> Unit,
    onOpenEditor: (Int) -> Unit,
) {
    StudioCard {
        Column(
            modifier = Modifier.padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    "Plugin chain",
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.Bold,
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    ChainActions.forEachIndexed { index, action ->
                        val key = state.keyBindings.keyFor(action)
                        val label = key?.let(KeyBindings::keyLabel) ?: "${index + 1}"
                        FilterChip(
                            selected = state.activeChain == index,
                            onClick = { onSelectChain(index) },
                            label = { Text(label) },
                        )
                    }
                }
            }
            val chainKeysText = ChainActions.joinToString(" · ") { state.keyBindings.labelFor(it) }
            Text(
                "Keys $chainKeysText switch the live chain — the loop keeps its recorded sound.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )

            val plugins = state.chains.getOrNull(state.activeChain).orEmpty()
            if (plugins.isEmpty()) {
                Text(
                    "Empty chain — dry signal.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            plugins.forEachIndexed { slot, name ->
                PluginSlotRow(
                    slot = slot,
                    name = name,
                    onMoveUp = { onMovePluginUp(slot) },
                    onOpenEditor = { onOpenEditor(slot) },
                    onRemove = { onRemovePlugin(slot) },
                )
            }

            AddPluginDropdownButton(
                availablePlugins = state.availablePlugins,
                modifier = Modifier.fillMaxWidth(),
                onAddPlugin = onAddPlugin,
            )
            if (Platform.isLinux) {
                OutlinedButton(
                    onClick = { PluginFilePicker.pick()?.let(onAddPluginFromPath) },
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("+ ADD FROM FILE…") }
                if (state.pluginScanDone && state.availablePlugins.isEmpty()) {
                    Text(
                        "No VST3 plugins found in ~/.vst3, /usr/lib/vst3 or /usr/local/lib/vst3. " +
                            "Put them there, or pick a .vst3 folder with ADD FROM FILE.",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        }
    }
}

@Composable
private fun PluginSlotRow(
    slot: Int,
    name: String,
    onMoveUp: () -> Unit,
    onOpenEditor: () -> Unit,
    onRemove: () -> Unit,
) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Text(
            "${slot + 1}.",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.width(20.dp),
        )
        Text(
            name.substringAfter(": "),
            style = MaterialTheme.typography.bodyMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier
                .weight(1f)
                .clickable(onClick = onOpenEditor),
        )
        TextButton(
            onClick = onMoveUp,
            enabled = slot > 0,
            contentPadding = PaddingValues(horizontal = 8.dp),
        ) { Text("↑") }
        TextButton(
            onClick = onOpenEditor,
            contentPadding = PaddingValues(horizontal = 8.dp),
        ) { Text("EDIT") }
        TextButton(
            onClick = onRemove,
            contentPadding = PaddingValues(horizontal = 8.dp),
        ) { Text("✕") }
    }
}

@Composable
private fun AddPluginDropdownButton(
    availablePlugins: List<String>,
    modifier: Modifier = Modifier,
    label: String = "+ ADD PLUGIN",
    onAddPlugin: (Int) -> Unit,
) {
    var expanded by remember { mutableStateOf(false) }
    Box(modifier = modifier) {
        OutlinedButton(
            onClick = { expanded = true },
            enabled = availablePlugins.isNotEmpty(),
            modifier = Modifier.fillMaxWidth(),
        ) { Text(label) }
        DropdownMenu(
            expanded = expanded,
            onDismissRequest = { expanded = false },
            modifier = Modifier.heightIn(max = 400.dp),
        ) {
            availablePlugins.forEachIndexed { index, name ->
                DropdownMenuItem(
                    text = { Text(name) },
                    onClick = {
                        expanded = false
                        onAddPlugin(index)
                    },
                )
            }
        }
    }
}

@Composable
private fun LoopFxCard(
    state: TransportUiState,
    onToggleEnabled: (Boolean) -> Unit,
    onMix: (Float) -> Unit,
    onAddPlugin: (Int) -> Unit,
    onAddPluginFromPath: (String) -> Unit,
    onRemovePlugin: (Int) -> Unit,
    onMovePluginUp: (Int) -> Unit,
    onOpenEditor: (Int) -> Unit,
) {
    StudioCard {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Row(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        "Loop-Effekte",
                        style = MaterialTheme.typography.titleMedium,
                        fontWeight = FontWeight.Bold,
                    )
                    Surface(
                        shape = RoundedCornerShape(6.dp),
                        color = MaterialTheme.colorScheme.primaryContainer,
                    ) {
                        Text(
                            text = "POST-LOOP",
                            modifier = Modifier.padding(horizontal = 7.dp, vertical = 2.dp),
                            style = MaterialTheme.typography.labelSmall,
                            fontWeight = FontWeight.Bold,
                            color = MaterialTheme.colorScheme.primary,
                        )
                    }
                }
                Row(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        text = if (state.loopFxEnabled) "An" else "Aus",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    Switch(
                        checked = state.loopFxEnabled,
                        onCheckedChange = onToggleEnabled,
                    )
                }
            }

            Text(
                "Effekte nur auf den geloopten Track — Drums, Klick & Live-Signal bleiben sauber.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )

            if (state.loopFxPlugins.isEmpty()) {
                Text(
                    "Kein Effekt aktiv — Loop läuft trocken.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            } else {
                state.loopFxPlugins.forEachIndexed { slot, name ->
                    PluginSlotRow(
                        slot = slot,
                        name = name,
                        onMoveUp = { onMovePluginUp(slot) },
                        onOpenEditor = { onOpenEditor(slot) },
                        onRemove = { onRemovePlugin(slot) },
                    )
                }
                GainSlider(
                    label = "Effekt-Mix (Dry/Wet)",
                    value = state.loopFxMix,
                    enabled = state.loopFxEnabled,
                    onValueChange = onMix,
                    valueRange = 0f..1f,
                )
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                AddPluginDropdownButton(
                    availablePlugins = state.availablePlugins,
                    modifier = Modifier.weight(1f),
                    onAddPlugin = onAddPlugin,
                )
                if (Platform.isLinux) {
                    OutlinedButton(
                        onClick = { PluginFilePicker.pick()?.let(onAddPluginFromPath) },
                    ) { Text("+ AUS DATEI…") }
                }
            }
        }
    }
}

@Composable
private fun LoopIndicator(state: TransportUiState) {
    val looper = state.looperState
    val rate = state.sampleRate

    val (label, color) = when (looper) {
        LooperState.EMPTY -> "EMPTY" to MaterialTheme.colorScheme.onSurfaceVariant
        LooperState.RECORDING -> "RECORDING" to RecordRed
        LooperState.PLAYING -> "PLAYING" to PlayGreen
        LooperState.OVERDUBBING -> "OVERDUBBING" to OverdubOrange
        LooperState.STOPPED -> "STOPPED" to MaterialTheme.colorScheme.onSurfaceVariant
        LooperState.COUNT_IN -> "COUNT-IN" to RecordRed
    }

    val beatFrames = framesPerBeat(rate, state.bpm)
    val beats = state.beatsPerBar()
    val barFrames = beatFrames * beats
    val autoLoopFrames =
        if (state.autoLoopEnabled && barFrames > 0) state.autoLoopBars * barFrames else 0

    val timeText = when {
        rate <= 0 -> "—"
        looper == LooperState.COUNT_IN && beatFrames > 0 -> {
            val beat = (state.positionFrames / beatFrames + 1).coerceIn(1, beats)
            if (state.countInBars > 1) {
                val bar = (state.countInBar + 1).coerceIn(1, state.countInBars)
                "Takt $bar/${state.countInBars} · Beat $beat / $beats"
            } else {
                "Beat $beat / $beats"
            }
        }
        looper == LooperState.RECORDING && autoLoopFrames > 0 ->
            "Bar ${(state.positionFrames / barFrames + 1).coerceIn(1, state.autoLoopBars)} / ${state.autoLoopBars}"
        looper == LooperState.RECORDING ->
            formatSeconds(state.positionFrames, rate)
        (looper == LooperState.PLAYING || looper == LooperState.OVERDUBBING) &&
            state.arrangementLength > 0 -> {
            val step = state.currentArrangementStep.coerceIn(0, state.arrangementLength - 1)
            val mask = state.arrangementStepMasks.getOrNull(step) ?: 0
            val srcLabel = AudioEngine.formatStepMask(mask)
            "Schritt ${step + 1}/${state.arrangementLength} ($srcLabel) · ${formatSeconds(state.positionFrames, rate)}"
        }
        state.loopLengthFrames > 0 ->
            "${formatSeconds(state.positionFrames, rate)} / ${formatSeconds(state.loopLengthFrames, rate)}"
        else -> "—"
    }

    val progress = when {
        looper == LooperState.COUNT_IN && barFrames > 0 -> {
            val totalCountInFrames = (state.countInBars.coerceAtLeast(1) * barFrames).toFloat()
            (state.countInBar * barFrames + state.positionFrames).toFloat() / totalCountInFrames
        }
        looper == LooperState.RECORDING && autoLoopFrames > 0 ->
            state.positionFrames.toFloat() / autoLoopFrames
        looper == LooperState.RECORDING && state.maxLoopFrames > 0 ->
            state.positionFrames.toFloat() / state.maxLoopFrames
        state.loopLengthFrames > 0 ->
            state.positionFrames.toFloat() / state.loopLengthFrames
        else -> 0f
    }

    Column(
        modifier = Modifier.fillMaxWidth(),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text(
            text = if (state.loopMuted && state.loopLengthFrames > 0) "$label · LOOP MUTED" else label,
            color = color,
            style = MaterialTheme.typography.titleMedium,
            fontWeight = FontWeight.Bold,
        )
        Text(
            text = timeText,
            style = MaterialTheme.typography.headlineMedium,
            fontWeight = FontWeight.Light,
        )
        LinearProgressIndicator(
            progress = { progress.coerceIn(0f, 1f) },
            modifier = Modifier
                .fillMaxWidth()
                .height(8.dp),
            color = color,
        )
    }
}

@Composable
private fun RecordButton(state: TransportUiState, onClick: () -> Unit) {
    val counting = state.looperState == LooperState.COUNT_IN
    val multiCountIn = counting && state.countInBars > 1
    val oneShot = state.loopMode == LoopMode.ONE_SHOT
    val label = when (state.looperState) {
        LooperState.RECORDING -> "SET\nLOOP"
        LooperState.EMPTY -> "REC"
        LooperState.PLAYING, LooperState.OVERDUBBING -> if (oneShot) "STOP" else "RE-\nREC"
        LooperState.STOPPED -> if (oneShot) "PLAY" else "RE-\nREC"
        LooperState.COUNT_IN -> {
            val beatFrames = framesPerBeat(state.sampleRate, state.bpm)
            if (beatFrames > 0) {
                val beat = (state.positionFrames / beatFrames + 1).coerceIn(1, state.beatsPerBar())
                if (multiCountIn) {
                    val bar = (state.countInBar + 1).coerceIn(1, state.countInBars)
                    "T$bar/${state.countInBars}\n$beat"
                } else {
                    "$beat"
                }
            } else {
                "…"
            }
        }
    }
    Button(
        onClick = onClick,
        enabled = state.engineRunning && !counting,
        shape = CircleShape,
        modifier = Modifier.size(120.dp),
        colors = ButtonDefaults.buttonColors(
            containerColor = RecordRed,
            contentColor = Color.White,
            disabledContainerColor = if (counting) RecordRed else ButtonDefaults.buttonColors().disabledContainerColor,
            disabledContentColor = if (counting) Color.White else ButtonDefaults.buttonColors().disabledContentColor,
        ),
    ) {
        Text(
            text = label,
            textAlign = TextAlign.Center,
            fontSize = when {
                multiCountIn -> 24.sp
                counting -> 44.sp
                else -> 20.sp
            },
            lineHeight = if (multiCountIn) 28.sp else 24.sp,
            fontWeight = FontWeight.Bold,
        )
    }
}

@Composable
private fun RhythmCard(
    state: TransportUiState,
    onBpm: (Int) -> Unit,
    onOpenBpmKeys: () -> Unit,
    onMetronome: (Boolean) -> Unit,
    onCountIn: (Boolean) -> Unit,
    onCountInBars: (Int) -> Unit,
    onDrums: (Boolean) -> Unit,
    onToggleMute: () -> Unit,
    onTimeSignature: (Int) -> Unit,
    onGroove: (Int) -> Unit,
    onAutoLoop: (Boolean) -> Unit,
    onAutoLoopBars: (Int) -> Unit,
    onVolume: (Float) -> Unit,
    onNumericFieldFocused: (Boolean) -> Unit,
) {
    val enabled = state.engineRunning
    val focusManager = LocalFocusManager.current
    StudioCard {
        Column(
            modifier = Modifier.padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    "Rhythm",
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.Bold,
                )
                Row(verticalAlignment = Alignment.CenterVertically) {
                    TextButton(onClick = onOpenBpmKeys) { Text("BPM-Tasten") }
                    Text(
                        "${state.bpm} BPM",
                        style = MaterialTheme.typography.titleMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                OutlinedButton(
                    onClick = { onBpm(state.bpm - 1) },
                    enabled = enabled,
                    shape = CircleShape,
                    contentPadding = PaddingValues(0.dp),
                    modifier = Modifier.size(36.dp),
                ) { Text("−") }
                Slider(
                    value = state.bpm.toFloat(),
                    onValueChange = { onBpm(it.toInt()) },
                    valueRange = TransportViewModel.MIN_BPM.toFloat()..TransportViewModel.MAX_BPM.toFloat(),
                    enabled = enabled,
                    modifier = Modifier.weight(1f),
                )
                OutlinedButton(
                    onClick = { onBpm(state.bpm + 1) },
                    enabled = enabled,
                    shape = CircleShape,
                    contentPadding = PaddingValues(0.dp),
                    modifier = Modifier.size(36.dp),
                ) { Text("+") }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    "Time",
                    style = MaterialTheme.typography.bodyLarge,
                    modifier = Modifier.weight(1f),
                )
                state.rhythm.timeSignatureNames.forEachIndexed { index, name ->
                    FilterChip(
                        selected = state.timeSignature == index,
                        onClick = { onTimeSignature(index) },
                        label = { Text(name) },
                        enabled = enabled,
                    )
                }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("Metronome", style = MaterialTheme.typography.bodyLarge)
                Switch(
                    checked = state.metronomeEnabled,
                    onCheckedChange = onMetronome,
                    enabled = enabled,
                )
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("Count-in", style = MaterialTheme.typography.bodyLarge)
                Row(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    var countInMenuOpen by remember { mutableStateOf(false) }
                    Box {
                        OutlinedButton(
                            onClick = { countInMenuOpen = true },
                            enabled = enabled,
                            contentPadding = PaddingValues(horizontal = 12.dp, vertical = 4.dp),
                        ) {
                            Text("${state.countInBars} ${if (state.countInBars == 1) "Takt" else "Takte"} ▾")
                        }
                        DropdownMenu(
                            expanded = countInMenuOpen,
                            onDismissRequest = { countInMenuOpen = false },
                        ) {
                            (1..4).forEach { bars ->
                                DropdownMenuItem(
                                    text = { Text("$bars ${if (bars == 1) "Takt" else "Takte"}") },
                                    onClick = {
                                        countInMenuOpen = false
                                        onCountInBars(bars)
                                    },
                                )
                            }
                        }
                    }
                    Switch(
                        checked = state.countInEnabled,
                        onCheckedChange = {
                            focusManager.clearFocus()
                            onCountIn(it)
                        },
                        enabled = enabled,
                    )
                }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("Drums", style = MaterialTheme.typography.bodyLarge)
                Row(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    // Live drop-out — the clock keeps running underneath, so
                    // unmuting always lands back in the groove in time.
                    val muteKey = state.keyBindings.keyFor(KeyAction.DRUMS_MUTE)
                    val muteLabel = if (muteKey != null) "Mute (${KeyBindings.keyLabel(muteKey)})" else "Mute"
                    FilterChip(
                        selected = state.drumsMuted,
                        onClick = onToggleMute,
                        label = { Text(muteLabel) },
                        enabled = enabled && state.drumsEnabled,
                    )
                    Switch(
                        checked = state.drumsEnabled,
                        onCheckedChange = onDrums,
                        enabled = enabled,
                    )
                }
            }

            val grooves = state.rhythm.groovesFor(state.timeSignature)
            if (grooves.isNotEmpty()) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        "Groove",
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        modifier = Modifier.weight(1f),
                    )
                    var expanded by remember { mutableStateOf(false) }
                    Box {
                        OutlinedButton(
                            onClick = { expanded = true },
                            enabled = enabled,
                        ) { Text(state.rhythm.grooveName(state.groove)) }
                        DropdownMenu(
                            expanded = expanded,
                            onDismissRequest = { expanded = false },
                        ) {
                            grooves.forEach { index ->
                                DropdownMenuItem(
                                    text = { Text(state.rhythm.grooveName(index)) },
                                    onClick = {
                                        expanded = false
                                        onGroove(index)
                                    },
                                )
                            }
                        }
                    }
                }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("Auto-loop", style = MaterialTheme.typography.bodyLarge)
                Switch(
                    checked = state.autoLoopEnabled,
                    onCheckedChange = {
                        focusManager.clearFocus()
                        onAutoLoop(it)
                    },
                    enabled = enabled,
                )
            }

            if (state.autoLoopEnabled) {
                var barsField by remember {
                    val init = state.autoLoopBars.toString()
                    mutableStateOf(TextFieldValue(init, TextRange(init.length)))
                }
                LaunchedEffect(state.autoLoopBars) {
                    if (barsField.text.toIntOrNull() != state.autoLoopBars) {
                        val txt = state.autoLoopBars.toString()
                        barsField = TextFieldValue(txt, TextRange(txt.length))
                    }
                }
                Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(
                            "Takte (1–32)",
                            style = MaterialTheme.typography.bodyMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            modifier = Modifier.weight(1f),
                        )
                        OutlinedButton(
                            onClick = {
                                focusManager.clearFocus()
                                onAutoLoopBars(state.autoLoopBars - 1)
                            },
                            enabled = enabled && state.autoLoopBars > 1,
                            contentPadding = PaddingValues(horizontal = 10.dp, vertical = 4.dp),
                        ) { Text("−") }
                        OutlinedTextField(
                            value = barsField,
                            onValueChange = { next ->
                                val digits = next.text.filter { it.isDigit() }.take(2)
                                val selStart = next.selection.start.coerceIn(0, digits.length)
                                val selEnd = next.selection.end.coerceIn(0, digits.length)
                                barsField = next.copy(text = digits, selection = TextRange(selStart, selEnd))
                                val parsed = digits.toIntOrNull()
                                if (parsed != null && parsed in 1..AudioEngine.MAX_BARS) {
                                    onAutoLoopBars(parsed)
                                }
                            },
                            enabled = enabled,
                            singleLine = true,
                            modifier = Modifier
                                .width(72.dp)
                                .onPreviewKeyEvent { ev ->
                                    if (ev.type == KeyEventType.KeyDown &&
                                        (ev.key == Key.Enter || ev.key == Key.NumPadEnter || ev.key == Key.Escape)
                                    ) {
                                        if (ev.key == Key.Escape) {
                                            val txt = state.autoLoopBars.toString()
                                            barsField = TextFieldValue(txt, TextRange(txt.length))
                                        } else {
                                            val parsed = barsField.text.toIntOrNull()
                                            if (parsed == null || parsed !in 1..AudioEngine.MAX_BARS) {
                                                val txt = state.autoLoopBars.toString()
                                                barsField = TextFieldValue(txt, TextRange(txt.length))
                                            }
                                        }
                                        focusManager.clearFocus()
                                        true
                                    } else {
                                        false
                                    }
                                }
                                .onFocusChanged { focus ->
                                    onNumericFieldFocused(focus.isFocused)
                                    if (focus.isFocused) {
                                        barsField = barsField.copy(
                                            selection = TextRange(0, barsField.text.length),
                                        )
                                    } else {
                                        val parsed = barsField.text.toIntOrNull()
                                        if (parsed == null || parsed !in 1..AudioEngine.MAX_BARS) {
                                            val txt = state.autoLoopBars.toString()
                                            barsField = TextFieldValue(txt, TextRange(txt.length))
                                        }
                                    }
                                },
                        )
                        OutlinedButton(
                            onClick = {
                                focusManager.clearFocus()
                                onAutoLoopBars(state.autoLoopBars + 1)
                            },
                            enabled = enabled && state.autoLoopBars < AudioEngine.MAX_BARS,
                            contentPadding = PaddingValues(horizontal = 10.dp, vertical = 4.dp),
                        ) { Text("+") }
                    }
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(6.dp),
                    ) {
                        AutoLoopBarChoices.forEach { bars ->
                            FilterChip(
                                selected = state.autoLoopBars == bars,
                                onClick = {
                                    focusManager.clearFocus()
                                    onAutoLoopBars(bars)
                                },
                                label = { Text("$bars") },
                                enabled = enabled,
                            )
                        }
                    }
                }
            }

            GainSlider(
                label = "Drums & click volume",
                value = state.rhythmVolume,
                enabled = enabled,
                onValueChange = onVolume,
                valueRange = 0f..2f,
            )
        }
    }
}

@Composable
private fun LoopPickerDialog(
    loops: List<SavedLoop>,
    onPick: (SavedLoop) -> Unit,
    onDismiss: () -> Unit,
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Saved loops") },
        text = {
            if (loops.isEmpty()) {
                Text("No saved loops yet. Record one and press SAVE.")
            } else {
                LazyColumn(modifier = Modifier.heightIn(max = 400.dp)) {
                    items(loops) { loop ->
                        Column(
                            modifier = Modifier
                                .fillMaxWidth()
                                .clickable { onPick(loop) }
                                .padding(vertical = 10.dp),
                        ) {
                            Text(loop.name, style = MaterialTheme.typography.bodyLarge)
                            if (loop.durationMs > 0) {
                                Text(
                                    String.format(
                                        Locale.US, "%.1f s", loop.durationMs / 1000.0,
                                    ),
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                            }
                        }
                    }
                }
            }
        },
        confirmButton = {},
        dismissButton = {
            TextButton(onClick = onDismiss) { Text("Cancel") }
        },
    )
}

@Composable
private fun LevelMeter(label: String, peak: Float) {
    val db = 20.0 * kotlin.math.log10(peak.coerceAtLeast(1e-4f).toDouble())
    val progress = ((db + 60.0) / 60.0).toFloat().coerceIn(0f, 1f)
    val color = when {
        db >= -1.0 -> RecordRed          // clipping / hard limiter engaged
        db >= -9.0 -> OverdubOrange
        else -> PlayGreen
    }
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text(
            label,
            style = MaterialTheme.typography.bodySmall,
            modifier = Modifier.width(28.dp),
        )
        LinearProgressIndicator(
            progress = { progress },
            modifier = Modifier
                .weight(1f)
                .height(10.dp),
            color = color,
        )
        Text(
            if (db <= -79.9) "-inf dB" else String.format(Locale.US, "%.1f dB", db),
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.width(64.dp),
            textAlign = TextAlign.End,
        )
    }
}

@Composable
private fun GainSlider(
    label: String,
    value: Float,
    enabled: Boolean,
    onValueChange: (Float) -> Unit,
    valueRange: ClosedFloatingPointRange<Float> = 0f..4f,
) {
    Column {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Text(label, style = MaterialTheme.typography.bodyMedium)
            Text(
                String.format(Locale.US, "%.0f%%", value * 100),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        Slider(
            value = value,
            onValueChange = onValueChange,
            valueRange = valueRange,
            enabled = enabled,
        )
    }
}

@Composable
private fun KeyBindingsButton(
    state: TransportUiState,
    onCapture: (KeyAction?) -> Unit,
    onAssign: (KeyAction, Key?) -> Unit,
    onReset: () -> Unit,
) {
    var showDialog by remember { mutableStateOf(false) }

    OutlinedButton(onClick = { showDialog = true }) {
        Text("Tasten")
    }

    if (showDialog) {
        KeyBindingsDialog(
            state = state,
            onCapture = onCapture,
            onAssign = onAssign,
            onReset = onReset,
            onDismiss = {
                onCapture(null)
                showDialog = false
            },
        )
    }
}

@Composable
private fun KeyBindingsDialog(
    state: TransportUiState,
    onCapture: (KeyAction?) -> Unit,
    onAssign: (KeyAction, Key?) -> Unit,
    onReset: () -> Unit,
    onDismiss: () -> Unit,
) {
    DisposableEffect(Unit) {
        onDispose { onCapture(null) }
    }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Tastenbelegung") },
        text = {
            Column(
                modifier = Modifier.widthIn(min = 380.dp, max = 520.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text(
                    "Klicke auf ein Tastenfeld und drücke die gewünschte Taste " +
                        "(Esc = Abbrechen, Backspace/Entf = Belegung löschen). " +
                        "In Textfeldern und geöffneten VST/AU-Plugin-Fenstern (z. B. beim Suchen) " +
                        "funktionieren Leertaste und Buchstaben weiterhin normal.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                HorizontalDivider()
                LazyColumn(
                    modifier = Modifier.heightIn(max = 380.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp),
                ) {
                    items(KeyAction.entries) { action ->
                        val capturing = state.capturingKeyFor == action
                        val currentKey = state.keyBindings.keyFor(action)
                        Row(
                            modifier = Modifier
                                .fillMaxWidth()
                                .padding(vertical = 2.dp),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Column(modifier = Modifier.weight(1f).padding(end = 8.dp)) {
                                Text(
                                    action.title,
                                    style = MaterialTheme.typography.bodyMedium,
                                    fontWeight = FontWeight.Medium,
                                )
                                Text(
                                    action.description,
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                            }
                            Row(
                                horizontalArrangement = Arrangement.spacedBy(4.dp),
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                OutlinedButton(
                                    onClick = {
                                        onCapture(if (capturing) null else action)
                                    },
                                    border = if (capturing) {
                                        BorderStroke(2.dp, MaterialTheme.colorScheme.primary)
                                    } else {
                                        ButtonDefaults.outlinedButtonBorder()
                                    },
                                    contentPadding = PaddingValues(horizontal = 12.dp, vertical = 6.dp),
                                ) {
                                    Text(
                                        text = if (capturing) {
                                            "Taste drücken…"
                                        } else {
                                            state.keyBindings.labelFor(action)
                                        },
                                        color = if (capturing) {
                                            MaterialTheme.colorScheme.primary
                                        } else {
                                            MaterialTheme.colorScheme.onSurface
                                        },
                                        fontWeight = if (capturing) FontWeight.Bold else FontWeight.Normal,
                                    )
                                }
                                if (currentKey != null) {
                                    TextButton(
                                        onClick = { onAssign(action, null) },
                                        contentPadding = PaddingValues(horizontal = 6.dp),
                                    ) {
                                        Text("✕")
                                    }
                                }
                            }
                        }
                    }
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss) { Text("Fertig") }
        },
        dismissButton = {
            TextButton(onClick = onReset) { Text("Standard") }
        },
    )
}

/** Shown after Ctrl+B while NicheLooper waits for the command key. */
@Composable
private fun CommandBanner() {
    Card(
        modifier = Modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.primaryContainer),
    ) {
        Text(
            "Befehl:  L = Looper-Modus wechseln  ·  V = BPM-Tasten  ·  Esc = Abbrechen",
            modifier = Modifier.padding(horizontal = 16.dp, vertical = 10.dp),
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onPrimaryContainer,
        )
    }
}

/** Ctrl+B, V: stores tempos on keys; Shift + key then jumps to that tempo. */
@Composable
private fun BpmKeysDialog(
    state: TransportUiState,
    onCapture: (Boolean) -> Unit,
    onPut: (Key, Int) -> Unit,
    onRemove: (Key) -> Unit,
    onTextFieldFocused: (Boolean) -> Unit,
    onDismiss: () -> Unit,
) {
    var bpmText by remember { mutableStateOf("") }
    DisposableEffect(Unit) {
        onDispose {
            onCapture(false)
            onTextFieldFocused(false)
        }
    }
    val draft = state.bpmKeyDraft
    val bpm = bpmText.trim().toIntOrNull()
        ?.takeIf { it in TransportViewModel.MIN_BPM..TransportViewModel.MAX_BPM }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("BPM-Tasten") },
        text = {
            Column(
                modifier = Modifier.widthIn(min = 380.dp, max = 520.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text(
                    "Taste wählen, Tempo eintragen, „Hinzufügen“. Danach setzt ⇧ + Taste " +
                        "das Tempo sofort (z. B. ⇧ N → 99 BPM). Die normale Belegung der Taste bleibt.",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                HorizontalDivider()
                if (state.bpmKeys.entries.isEmpty()) {
                    Text(
                        "Noch keine BPM-Tasten",
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                LazyColumn(
                    modifier = Modifier.heightIn(max = 260.dp),
                    verticalArrangement = Arrangement.spacedBy(4.dp),
                ) {
                    items(state.bpmKeys.entries) { (key, tempo) ->
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text("⇧ ${KeyBindings.keyLabel(key)}", style = MaterialTheme.typography.bodyLarge)
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                Text("$tempo BPM", style = MaterialTheme.typography.bodyLarge)
                                TextButton(
                                    onClick = { onRemove(key) },
                                    contentPadding = PaddingValues(horizontal = 6.dp),
                                ) { Text("✕") }
                            }
                        }
                    }
                }
                HorizontalDivider()
                Row(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    OutlinedButton(
                        onClick = { onCapture(!state.capturingBpmKey) },
                        border = if (state.capturingBpmKey) {
                            BorderStroke(2.dp, MaterialTheme.colorScheme.primary)
                        } else {
                            ButtonDefaults.outlinedButtonBorder()
                        },
                    ) {
                        Text(
                            when {
                                state.capturingBpmKey -> "Taste drücken…"
                                draft != null -> "⇧ ${KeyBindings.keyLabel(draft)}"
                                else -> "Taste wählen"
                            },
                        )
                    }
                    OutlinedTextField(
                        value = bpmText,
                        onValueChange = { text -> bpmText = text.filter(Char::isDigit).take(3) },
                        modifier = Modifier
                            .width(110.dp)
                            .onFocusChanged { onTextFieldFocused(it.isFocused) },
                        singleLine = true,
                        label = { Text("BPM") },
                    )
                    Button(
                        onClick = {
                            if (draft != null && bpm != null) {
                                onPut(draft, bpm)
                                bpmText = ""
                            }
                        },
                        enabled = draft != null && bpm != null,
                    ) { Text("Hinzufügen") }
                }
                if (bpmText.isNotBlank() && bpm == null) {
                    Text(
                        "Tempo ${TransportViewModel.MIN_BPM}–${TransportViewModel.MAX_BPM} BPM",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.error,
                    )
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss) { Text("Fertig") }
        },
    )
}

@Composable
private fun PresetMenu(
    state: TransportUiState,
    onSave: (String) -> Unit,
    onLoad: (String) -> Unit,
    onDelete: (String) -> Unit,
    onRefresh: () -> Unit,
    onTextFieldFocused: (Boolean) -> Unit,
) {
    var expanded by remember { mutableStateOf(false) }
    var showSaveDialog by remember { mutableStateOf(false) }
    var name by remember { mutableStateOf("") }

    Box {
        OutlinedButton(onClick = { onRefresh(); expanded = true }) {
            Text("Presets ▾")
        }
        DropdownMenu(
            expanded = expanded,
            onDismissRequest = { expanded = false },
            modifier = Modifier.widthIn(max = 260.dp),
        ) {
            DropdownMenuItem(
                text = { Text("Als Preset speichern…") },
                onClick = { expanded = false; showSaveDialog = true },
            )
            if (state.presets.isEmpty()) {
                DropdownMenuItem(
                    text = {
                        Text(
                            "Noch keine Presets",
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    },
                    onClick = {},
                    enabled = false,
                )
            } else {
                HorizontalDivider()
                state.presets.forEach { preset ->
                    DropdownMenuItem(
                        text = {
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                Text(
                                    preset,
                                    modifier = Modifier.weight(1f),
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                                // ✎ = aktuellen Stand in dieses Preset
                                // ueberschreiben (in-place bearbeiten).
                                Text(
                                    "✎",
                                    modifier = Modifier
                                        .padding(end = 8.dp)
                                        .clickable {
                                            onSave(preset)
                                            onRefresh()
                                            expanded = false
                                        },
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                                Text(
                                    "✕",
                                    modifier = Modifier.clickable {
                                        onDelete(preset)
                                        onRefresh()
                                        expanded = false
                                    },
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                            }
                        },
                        onClick = { expanded = false; onLoad(preset) },
                    )
                }
            }
        }
    }

    if (showSaveDialog) {
        DisposableEffect(Unit) {
            onTextFieldFocused(true)
            onDispose { onTextFieldFocused(false) }
        }
        AlertDialog(
            onDismissRequest = { showSaveDialog = false; name = "" },
            title = { Text("Preset speichern") },
            text = {
                OutlinedTextField(
                    value = name,
                    onValueChange = { name = it },
                    modifier = Modifier.onFocusChanged { onTextFieldFocused(it.isFocused) },
                    singleLine = true,
                    label = { Text("Name") },
                )
            },
            confirmButton = {
                TextButton(
                    onClick = {
                        if (name.isNotBlank()) {
                            onSave(name.trim())
                            showSaveDialog = false
                            name = ""
                        }
                    },
                ) { Text("Speichern") }
            },
            dismissButton = {
                TextButton(onClick = { showSaveDialog = false; name = "" }) { Text("Abbrechen") }
            },
        )
    }
}

private fun formatSeconds(frames: Int, sampleRate: Int): String {
    val totalSeconds = frames.toDouble() / sampleRate
    val minutes = (totalSeconds / 60).toInt()
    val seconds = totalSeconds - minutes * 60
    return String.format(Locale.US, "%d:%04.1f", minutes, seconds)
}
