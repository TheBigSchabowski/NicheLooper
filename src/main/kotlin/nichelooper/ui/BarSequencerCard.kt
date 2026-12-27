package nichelooper.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.util.Locale
import nichelooper.audio.AudioEngine
import nichelooper.audio.LooperState

private val BarPalette = listOf(
    Color(0xFF38BDF8), // T1 Cyan
    Color(0xFFFB923C), // T2 Orange
    Color(0xFF34D399), // T3 Emerald
    Color(0xFFF472B6), // T4 Pink
    Color(0xFFA78BFA), // T5 Violet
    Color(0xFFFACC15), // T6 Yellow
    Color(0xFFFB7185), // T7 Rose
    Color(0xFF2DD4BF), // T8 Teal
    Color(0xFF818CF8), // T9 Indigo
    Color(0xFFA3E635), // T10 Lime
    Color(0xFFF59E0B), // T11 Amber
    Color(0xFF0EA5E9), // T12 Sky
)

private val AmberHighlight = Color(0xFFFBBF24)
private val PlayheadGreen = Color(0xFF43A047)

private fun barColor(barIndex: Int): Color =
    BarPalette[(barIndex.coerceAtLeast(0)) % BarPalette.size]

private const val VISIBLE_COLS = 16
private const val VISIBLE_ROWS = 8

@Composable
fun BarSequencerCard(
    state: TransportUiState,
    onSelectStep: (Int) -> Unit,
    onToggleCell: (step: Int, barIndex: Int) -> Unit,
    onPaintCell: (step: Int, barIndex: Int, enabled: Boolean) -> Unit,
    onClearStep: (Int) -> Unit,
    onSetLength: (Int) -> Unit,
    onMoveStep: (delta: Int) -> Unit,
    onDuplicateStep: () -> Unit,
    onReset: () -> Unit,
    onNumericFieldFocused: (Boolean) -> Unit,
) {
    val recBars = state.recordedBars
    val arrLen = state.arrangementLength
    val enabled = state.engineRunning && recBars > 0
    val focusManager = LocalFocusManager.current

    var page by remember { mutableStateOf(0) }
    var rowOffset by remember { mutableStateOf(0) }
    var lengthField by remember {
        val init = if (arrLen > 0) arrLen.toString() else "0"
        mutableStateOf(TextFieldValue(init, TextRange(init.length)))
    }
    LaunchedEffect(arrLen) {
        val txt = if (arrLen > 0) arrLen.toString() else "0"
        if (lengthField.text.toIntOrNull() != arrLen) {
            lengthField = TextFieldValue(txt, TextRange(txt.length))
        }
    }

    val cellInactiveBg = MaterialTheme.colorScheme.background.copy(alpha = 0.55f)
    val cellBeatBg = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.90f)
    val cellStepBg = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f)

    val maxRowOffset = (recBars - VISIBLE_ROWS).coerceAtLeast(0)
    if (rowOffset > maxRowOffset) {
        rowOffset = maxRowOffset
    }

    val isPlaying = state.looperState == LooperState.PLAYING ||
        state.looperState == LooperState.OVERDUBBING
    val barProgress = if (state.barLengthFrames > 0) {
        (state.currentBarFrame.toFloat() / state.barLengthFrames.toFloat()).coerceIn(0f, 1f)
    } else {
        0f
    }

    StudioCard {
        Column(
            modifier = Modifier.padding(14.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            // Toolbar
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "Takt-Sequencer",
                        style = MaterialTheme.typography.titleMedium,
                        fontWeight = FontWeight.Bold,
                    )
                    Text(
                        text = if (recBars > 0) {
                            "Aufnahme: $recBars ${if (recBars == 1) "Takt" else "Takte"} • Ablauf: $arrLen ${if (arrLen == 1) "Schritt" else "Schritte"} • Mehrfachauswahl je Schritt (z. B. T1+T2)"
                        } else {
                            "Mehrfachauswahl pro Schritt für mehrstimmige Loops (z. B. T1+T2) — antippen & ziehen wie Hydrogen"
                        },
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }

                Row(
                    horizontalArrangement = Arrangement.spacedBy(4.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    FilterChip(
                        selected = page == 0,
                        onClick = { page = 0 },
                        label = { Text("1–16", fontSize = 11.sp) },
                    )
                    FilterChip(
                        selected = page == 1,
                        onClick = { page = 1 },
                        label = { Text("17–32", fontSize = 11.sp) },
                    )
                }
            }

            // Arrangement editing controls
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = "Ablauf",
                    style = MaterialTheme.typography.labelMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                SeqSmallButton(
                    label = "−",
                    enabled = enabled && arrLen > 1,
                    onClick = {
                        focusManager.clearFocus()
                        onSetLength(arrLen - 1)
                    },
                )
                OutlinedTextField(
                    value = lengthField,
                    onValueChange = { next ->
                        val digits = next.text.filter { it.isDigit() }.take(2)
                        val selStart = next.selection.start.coerceIn(0, digits.length)
                        val selEnd = next.selection.end.coerceIn(0, digits.length)
                        lengthField = next.copy(text = digits, selection = TextRange(selStart, selEnd))
                        val parsed = digits.toIntOrNull()
                        if (parsed != null && parsed in 1..AudioEngine.MAX_ARRANGEMENT_STEPS) {
                            onSetLength(parsed)
                        }
                    },
                    enabled = enabled,
                    singleLine = true,
                    modifier = Modifier
                        .width(64.dp)
                        .onPreviewKeyEvent { ev ->
                            if (ev.type == KeyEventType.KeyDown &&
                                (ev.key == Key.Enter || ev.key == Key.NumPadEnter || ev.key == Key.Escape)
                            ) {
                                val fallback = if (arrLen > 0) arrLen.toString() else "0"
                                if (ev.key == Key.Escape) {
                                    lengthField = TextFieldValue(fallback, TextRange(fallback.length))
                                } else {
                                    val parsed = lengthField.text.toIntOrNull()
                                    if (parsed == null || parsed !in 1..AudioEngine.MAX_ARRANGEMENT_STEPS) {
                                        lengthField = TextFieldValue(fallback, TextRange(fallback.length))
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
                                lengthField = lengthField.copy(
                                    selection = TextRange(0, lengthField.text.length),
                                )
                            } else {
                                val parsed = lengthField.text.toIntOrNull()
                                if (parsed == null || parsed !in 1..AudioEngine.MAX_ARRANGEMENT_STEPS) {
                                    val txt = if (arrLen > 0) arrLen.toString() else "0"
                                    lengthField = TextFieldValue(txt, TextRange(txt.length))
                                }
                            }
                        },
                )
                SeqSmallButton(
                    label = "+",
                    enabled = enabled && arrLen < AudioEngine.MAX_ARRANGEMENT_STEPS,
                    onClick = {
                        focusManager.clearFocus()
                        onSetLength(arrLen + 1)
                    },
                )

                Spacer(Modifier.weight(1f))

                SeqSmallButton(
                    label = "←",
                    enabled = enabled && state.selectedArrangementStep > 0,
                    onClick = {
                        focusManager.clearFocus()
                        val nextSel = (state.selectedArrangementStep - 1).coerceAtLeast(0)
                        onMoveStep(-1)
                        page = nextSel / VISIBLE_COLS
                    },
                )
                SeqSmallButton(
                    label = "→",
                    enabled = enabled && state.selectedArrangementStep + 1 < arrLen,
                    onClick = {
                        focusManager.clearFocus()
                        val nextSel = (state.selectedArrangementStep + 1).coerceAtMost((arrLen - 1).coerceAtLeast(0))
                        onMoveStep(1)
                        page = nextSel / VISIBLE_COLS
                    },
                )
                SeqSmallButton(
                    label = "+×",
                    enabled = enabled && arrLen < AudioEngine.MAX_ARRANGEMENT_STEPS,
                    onClick = {
                        focusManager.clearFocus()
                        val nextSel = (state.selectedArrangementStep + 1).coerceAtMost(AudioEngine.MAX_ARRANGEMENT_STEPS - 1)
                        onDuplicateStep()
                        page = nextSel / VISIBLE_COLS
                    },
                )
                SeqSmallButton(
                    label = "✕",
                    enabled = enabled && arrLen > 0,
                    onClick = {
                        focusManager.clearFocus()
                        onClearStep(state.selectedArrangementStep)
                    },
                )
                SeqSmallButton(
                    label = "1:1",
                    enabled = enabled,
                    onClick = {
                        focusManager.clearFocus()
                        onReset()
                        page = 0
                    },
                )
            }

            if (state.looperState == LooperState.COUNT_IN ||
                state.looperState == LooperState.RECORDING
            ) {
                val beatFrames = if (state.sampleRate > 0 && state.bpm > 0) {
                    state.sampleRate * 60 / state.bpm
                } else {
                    0
                }
                val beats = state.rhythm.beatsPerBar(state.timeSignature)
                val barFrames = beatFrames * beats
                val isCountIn = state.looperState == LooperState.COUNT_IN
                val bannerColor = if (isCountIn) AmberHighlight else Color(0xFFE53935)
                val bannerText = if (isCountIn) {
                    val beat = if (beatFrames > 0) {
                        (state.positionFrames / beatFrames + 1).coerceIn(1, beats)
                    } else {
                        1
                    }
                    if (state.countInBars > 1) {
                        val bar = (state.countInBar + 1).coerceIn(1, state.countInBars)
                        "Vorzähler: Takt $bar/${state.countInBars} · Beat $beat/$beats"
                    } else {
                        "Vorzähler: Beat $beat/$beats"
                    }
                } else if (state.autoLoopEnabled && barFrames > 0) {
                    val recBar = (state.positionFrames / barFrames + 1).coerceIn(1, state.autoLoopBars)
                    "Aufnahme: Takt $recBar / ${state.autoLoopBars}"
                } else if (state.sampleRate > 0) {
                    val sec = state.positionFrames.toDouble() / state.sampleRate.toDouble()
                    String.format(Locale.US, "Aufnahme: %.1f s", sec)
                } else {
                    "Aufnahme läuft…"
                }
                val bannerProgress = when {
                    isCountIn && barFrames > 0 ->
                        (state.countInBar * barFrames + state.positionFrames).toFloat() /
                            (state.countInBars.coerceAtLeast(1) * barFrames).toFloat()
                    !isCountIn && state.autoLoopEnabled && barFrames > 0 ->
                        state.positionFrames.toFloat() / (state.autoLoopBars * barFrames).toFloat()
                    !isCountIn && state.maxLoopFrames > 0 ->
                        state.positionFrames.toFloat() / state.maxLoopFrames.toFloat()
                    else -> 0f
                }.coerceIn(0f, 1f)

                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(8.dp))
                        .background(bannerColor.copy(alpha = 0.14f))
                        .border(1.dp, bannerColor.copy(alpha = 0.65f), RoundedCornerShape(8.dp))
                        .padding(horizontal = 12.dp, vertical = 8.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp),
                ) {
                    Text(
                        text = bannerText,
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.Bold,
                        color = bannerColor,
                    )
                    LinearProgressIndicator(
                        progress = { bannerProgress },
                        modifier = Modifier.fillMaxWidth().height(6.dp),
                        color = bannerColor,
                    )
                }
            }

            if (recBars <= 0) {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(120.dp)
                        .clip(RoundedCornerShape(8.dp))
                        .background(cellInactiveBg)
                        .border(1.dp, MaterialTheme.colorScheme.outline, RoundedCornerShape(8.dp))
                        .padding(16.dp),
                    contentAlignment = Alignment.Center,
                ) {
                    Column(
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.spacedBy(6.dp),
                    ) {
                        Text(
                            text = "Noch kein Loop aufgenommen",
                            style = MaterialTheme.typography.titleSmall,
                            fontWeight = FontWeight.SemiBold,
                        )
                        Text(
                            text = "Wähle unten bis zu 32 Takte und nimm einen Loop auf — danach kannst du hier einzelne Takte beliebig oft wiederholen, stummschalten oder verschieben.",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            textAlign = TextAlign.Center,
                        )
                    }
                }
            } else {
                val stepOffset = page * VISIBLE_COLS

                // Column header row
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.spacedBy(4.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    // Top-left scroll buttons if > 8 bars
                    if (recBars > VISIBLE_ROWS) {
                        Row(
                            modifier = Modifier.width(86.dp),
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                        ) {
                            SeqSmallButton(
                                label = "▲",
                                enabled = rowOffset > 0,
                                modifier = Modifier.weight(1f),
                                onClick = { rowOffset = (rowOffset - 1).coerceAtLeast(0) },
                            )
                            SeqSmallButton(
                                label = "▼",
                                enabled = rowOffset < maxRowOffset,
                                modifier = Modifier.weight(1f),
                                onClick = { rowOffset = (rowOffset + 1).coerceAtMost(maxRowOffset) },
                            )
                        }
                    } else {
                        Box(
                            modifier = Modifier
                                .width(86.dp)
                                .height(26.dp)
                                .clip(RoundedCornerShape(5.dp))
                                .background(cellInactiveBg),
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                text = "TAKTE",
                                fontSize = 10.sp,
                                fontWeight = FontWeight.Bold,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    }

                    Row(
                        modifier = Modifier.weight(1f),
                        horizontalArrangement = Arrangement.spacedBy(3.dp),
                    ) {
                        for (c in 0 until VISIBLE_COLS) {
                            val step = stepOffset + c
                            val activeCol = step < arrLen
                            val selected = activeCol && step == state.selectedArrangementStep
                            val playingCol = isPlaying && activeCol && step == state.currentArrangementStep
                            val hdrBg = when {
                                playingCol -> PlayheadGreen.copy(alpha = 0.28f)
                                activeCol -> MaterialTheme.colorScheme.surfaceVariant
                                else -> cellInactiveBg
                            }
                            val borderColor = when {
                                selected -> AmberHighlight
                                playingCol -> PlayheadGreen
                                else -> Color.Transparent
                            }
                            Box(
                                modifier = Modifier
                                    .weight(1f)
                                    .height(26.dp)
                                    .clip(RoundedCornerShape(5.dp))
                                    .background(hdrBg)
                                    .border(
                                        width = if (selected || playingCol) 1.5.dp else 0.dp,
                                        color = borderColor,
                                        shape = RoundedCornerShape(5.dp),
                                    )
                                    .clickable(enabled = activeCol) { onSelectStep(step) },
                                contentAlignment = Alignment.Center,
                            ) {
                                Text(
                                    text = "${step + 1}",
                                    fontSize = 10.sp,
                                    fontWeight = FontWeight.Bold,
                                    color = when {
                                        playingCol -> PlayheadGreen
                                        selected -> AmberHighlight
                                        activeCol -> MaterialTheme.colorScheme.onSurface
                                        else -> MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.4f)
                                    },
                                )
                                if (playingCol) {
                                    Box(
                                        modifier = Modifier
                                            .align(Alignment.BottomStart)
                                            .fillMaxWidth(barProgress.coerceAtLeast(0.05f))
                                            .height(3.dp)
                                            .background(PlayheadGreen),
                                    )
                                }
                            }
                        }
                    }
                }

                // Matrix rows
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    for (r in 0 until VISIBLE_ROWS) {
                        val barIdx = rowOffset + r
                        if (barIdx >= recBars) break
                        val bc = barColor(barIdx)
                        val barLevel = state.barLevels.getOrNull(barIdx)?.coerceIn(0f, 1f) ?: 0f

                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            // Row badge + mini audio meter
                            Row(
                                modifier = Modifier
                                    .width(86.dp)
                                    .height(30.dp)
                                    .clip(RoundedCornerShape(6.dp))
                                    .background(cellInactiveBg)
                                    .border(1.dp, bc.copy(alpha = 0.45f), RoundedCornerShape(6.dp))
                                    .padding(horizontal = 6.dp),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(5.dp),
                            ) {
                                Box(
                                    modifier = Modifier
                                        .width(6.dp)
                                        .height(16.dp)
                                        .clip(RoundedCornerShape(3.dp))
                                        .background(bc),
                                )
                                Text(
                                    text = "T${barIdx + 1}",
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.Bold,
                                    modifier = Modifier.width(26.dp),
                                )
                                Box(
                                    modifier = Modifier
                                        .weight(1f)
                                        .height(5.dp)
                                        .clip(RoundedCornerShape(3.dp))
                                        .background(MaterialTheme.colorScheme.surfaceVariant),
                                ) {
                                    if (barLevel > 0.01f) {
                                        Box(
                                            modifier = Modifier
                                                .fillMaxWidth(barLevel.coerceAtLeast(0.08f))
                                                .fillMaxHeight()
                                                .background(bc),
                                        )
                                    }
                                }
                            }

                            // 16 step pads (click to toggle, drag across columns to paint/erase)
                            var gridWidthPx by remember { mutableStateOf(1) }
                            var lastDraggedCol by remember { mutableStateOf(-1) }
                            var dragPaintEnable by remember { mutableStateOf(true) }
                            val latestMasks by rememberUpdatedState(state.arrangementStepMasks)
                            Row(
                                modifier = Modifier
                                    .weight(1f)
                                    .onSizeChanged { gridWidthPx = it.width.coerceAtLeast(1) }
                                    .pointerInput(barIdx, page, recBars, arrLen) {
                                        detectHorizontalDragGestures(
                                            onDragStart = { offset ->
                                                val col = ((offset.x / gridWidthPx) * VISIBLE_COLS)
                                                    .toInt()
                                                    .coerceIn(0, VISIBLE_COLS - 1)
                                                val startStep = stepOffset + col
                                                val curMask = latestMasks.getOrNull(startStep) ?: 0
                                                dragPaintEnable = !AudioEngine.isBarActive(curMask, barIdx)
                                                lastDraggedCol = col
                                                onPaintCell(startStep, barIdx, dragPaintEnable)
                                            },
                                            onDragEnd = { lastDraggedCol = -1 },
                                            onDragCancel = { lastDraggedCol = -1 },
                                            onHorizontalDrag = { change, _ ->
                                                val col = ((change.position.x / gridWidthPx) * VISIBLE_COLS)
                                                    .toInt()
                                                    .coerceIn(0, VISIBLE_COLS - 1)
                                                if (col != lastDraggedCol) {
                                                    lastDraggedCol = col
                                                    onPaintCell(stepOffset + col, barIdx, dragPaintEnable)
                                                }
                                            },
                                        )
                                    },
                                horizontalArrangement = Arrangement.spacedBy(3.dp),
                            ) {
                                for (c in 0 until VISIBLE_COLS) {
                                    val step = stepOffset + c
                                    val activeCol = step < arrLen
                                    val mask = if (activeCol) {
                                        state.arrangementStepMasks.getOrNull(step) ?: 0
                                    } else {
                                        0
                                    }
                                    val filled = activeCol && AudioEngine.isBarActive(mask, barIdx)
                                    val playingCell = isPlaying && activeCol && step == state.currentArrangementStep
                                    val selectedCell = activeCol && step == state.selectedArrangementStep

                                    val cellBg = when {
                                        filled -> bc.copy(alpha = if (playingCell) 1f else 0.85f)
                                        !activeCol -> cellInactiveBg
                                        c % 4 == 0 -> cellBeatBg
                                        else -> cellStepBg
                                    }
                                    val cellBorder = when {
                                        playingCell && filled -> Color.White
                                        playingCell -> PlayheadGreen
                                        selectedCell -> AmberHighlight
                                        activeCol -> MaterialTheme.colorScheme.outline.copy(alpha = 0.6f)
                                        else -> Color.Transparent
                                    }
                                    Box(
                                        modifier = Modifier
                                            .weight(1f)
                                            .height(30.dp)
                                            .clip(RoundedCornerShape(6.dp))
                                            .background(cellBg)
                                            .border(
                                                width = if (playingCell || selectedCell) 1.5.dp else 0.75.dp,
                                                color = cellBorder,
                                                shape = RoundedCornerShape(6.dp),
                                            )
                                            .clickable(enabled = state.engineRunning) {
                                                onToggleCell(step, barIdx)
                                            },
                                    ) {
                                        if (filled) {
                                            Box(
                                                modifier = Modifier
                                                    .align(Alignment.TopCenter)
                                                    .padding(top = 4.dp, start = 5.dp, end = 5.dp)
                                                    .fillMaxWidth()
                                                    .height(4.dp)
                                                    .clip(RoundedCornerShape(2.dp))
                                                    .background(Color.White.copy(alpha = if (playingCell) 0.9f else 0.45f)),
                                            )
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Bottom overview strip across all active steps (up to 32)
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(7.dp))
                        .background(cellInactiveBg)
                        .border(1.dp, MaterialTheme.colorScheme.outline, RoundedCornerShape(7.dp))
                        .padding(horizontal = 6.dp, vertical = 5.dp),
                    horizontalArrangement = Arrangement.spacedBy(3.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    for (s in 0 until arrLen) {
                        val mask = state.arrangementStepMasks.getOrNull(s) ?: 0
                        val activeBars = AudioEngine.activeBarsInMask(mask)
                        val playingChip = isPlaying && s == state.currentArrangementStep
                        val selectedChip = s == state.selectedArrangementStep
                        Box(
                            modifier = Modifier
                                .weight(1f)
                                .height(22.dp)
                                .clip(RoundedCornerShape(4.dp))
                                .background(
                                    when {
                                        activeBars.size == 1 -> barColor(activeBars[0]).copy(alpha = 0.88f)
                                        activeBars.isEmpty() -> MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f)
                                        else -> Color.Transparent
                                    },
                                )
                                .border(
                                    width = if (playingChip || selectedChip) 1.5.dp else 0.dp,
                                    color = when {
                                        playingChip -> Color.White
                                        selectedChip -> AmberHighlight
                                        else -> Color.Transparent
                                    },
                                    shape = RoundedCornerShape(4.dp),
                                )
                                .clickable {
                                    onSelectStep(s)
                                    page = s / VISIBLE_COLS
                                },
                            contentAlignment = Alignment.Center,
                        ) {
                            if (activeBars.size > 1) {
                                Column(modifier = Modifier.fillMaxSize()) {
                                    activeBars.take(4).forEach { b ->
                                        Box(
                                            modifier = Modifier
                                                .fillMaxWidth()
                                                .weight(1f)
                                                .background(barColor(b).copy(alpha = 0.88f)),
                                        )
                                    }
                                }
                            }
                            val chipText = when {
                                activeBars.isEmpty() -> "—"
                                activeBars.size == 1 -> "${activeBars[0] + 1}"
                                activeBars.size == 2 && arrLen <= 16 ->
                                    "${activeBars[0] + 1}+${activeBars[1] + 1}"
                                else -> "${activeBars.size}×"
                            }
                            Text(
                                text = chipText,
                                fontSize = if (arrLen > 20 || activeBars.size > 1) 9.sp else 10.sp,
                                fontWeight = FontWeight.Bold,
                                color = if (activeBars.isNotEmpty()) Color(0xFF0B1117) else MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun SeqSmallButton(
    label: String,
    enabled: Boolean,
    modifier: Modifier = Modifier,
    onClick: () -> Unit,
) {
    OutlinedButton(
        onClick = onClick,
        enabled = enabled,
        modifier = modifier.height(28.dp),
        contentPadding = PaddingValues(horizontal = 9.dp, vertical = 0.dp),
    ) {
        Text(text = label, fontSize = 11.sp, fontWeight = FontWeight.SemiBold)
    }
}
