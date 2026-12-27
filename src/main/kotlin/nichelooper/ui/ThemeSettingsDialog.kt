package nichelooper.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ThemeSettingsDialog(
    theme: ThemeSettings,
    onUpdateTheme: ((ThemeSettings) -> ThemeSettings) -> Unit,
    onTextFieldFocused: (Boolean) -> Unit,
    onDismiss: () -> Unit,
) {
    val resolved = ThemeResolver.resolve(theme)
    val colors = LocalNicheColors.current

    AlertDialog(
        onDismissRequest = {
            onTextFieldFocused(false)
            onDismiss()
        },
        title = { Text("Design & Farben") },
        text = {
            Column(
                modifier = Modifier
                    .heightIn(max = 520.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                Text("Thema", style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Medium)
                FlowRow(
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    for (preset in ThemePreset.entries) {
                        val spec = ThemeResolver.resolve(ThemeSettings(preset = preset))
                        PresetChip(
                            label = preset.label,
                            bgColor = Color(spec.background),
                            accentColor = Color(spec.accent),
                            selected = theme.preset == preset,
                            onClick = { onUpdateTheme { ThemeSettings(preset = preset) } },
                        )
                    }
                }

                ThemePreviewStrip(colors)

                HexColorRow(
                    title = "Hintergrund",
                    subtitle = "App-Hintergrund (#RRGGBB oder #AARRGGBB)",
                    storedHex = theme.backgroundHex,
                    resolvedArgb = resolved.background,
                    swatches = listOf("#2A0B14", "#16141A", "#0E1726", "#0E1D17", "#EB6E1F", "#F8F5F0"),
                    onTextFieldFocused = onTextFieldFocused,
                    onCommit = { hex -> onUpdateTheme { it.copy(backgroundHex = hex) } },
                )

                HexColorRow(
                    title = "Akzent & Buttons",
                    subtitle = "Hauptfarbe für Knöpfe und aktive Felder",
                    storedHex = theme.accentHex,
                    resolvedArgb = resolved.accent,
                    swatches = listOf("#BF2C4E", "#F2A541", "#3B98F0", "#3FA86C", "#B03600", "#B8741A"),
                    onTextFieldFocused = onTextFieldFocused,
                    onCommit = { hex -> onUpdateTheme { it.copy(accentHex = hex) } },
                )

                HexColorRow(
                    title = "Flächen & Karten",
                    subtitle = "Karten-Hintergrund (leer = automatisch)",
                    storedHex = theme.surfaceHex,
                    resolvedArgb = resolved.surface,
                    swatches = listOf("#3E1321", "#211E26", "#16243A", "#182D24", "#FFF2E4", "#FFFFFF"),
                    onTextFieldFocused = onTextFieldFocused,
                    onCommit = { hex -> onUpdateTheme { it.copy(surfaceHex = hex) } },
                )

                HexColorRow(
                    title = "Zweitfarbe",
                    subtitle = "Sekundärer Akzent (z. B. Takt-Badges)",
                    storedHex = theme.secondaryHex,
                    resolvedArgb = resolved.secondary,
                    swatches = listOf("#E6AC6E", "#3FB8A6", "#35C4B5", "#DBA644", "#9C1F1B", "#C87FA8"),
                    onTextFieldFocused = onTextFieldFocused,
                    onCommit = { hex -> onUpdateTheme { it.copy(secondaryHex = hex) } },
                )

                Column {
                    val alphaPct = (resolved.panelAlpha * 100).roundToInt()
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.SpaceBetween,
                    ) {
                        Text("Deckkraft der Felder", style = MaterialTheme.typography.bodyMedium)
                        Text(
                            if (alphaPct < 85) "Durchsichtig ($alphaPct %)" else "$alphaPct %",
                            style = MaterialTheme.typography.bodyMedium,
                            fontWeight = FontWeight.SemiBold,
                        )
                    }
                    Slider(
                        value = resolved.panelAlpha,
                        onValueChange = { next ->
                            val rounded = (next * 20f).roundToInt() / 20f
                            onUpdateTheme { it.copy(surfaceAlpha = rounded.coerceIn(0.20f, 1.00f)) }
                        },
                        valueRange = 0.20f..1.00f,
                    )
                }

                Text(
                    "Akzeptiert 3-, 4-, 6- oder 8-stellige Hex-Codes (#RRGGBB oder #AARRGGBB mit Transparenz).",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        },
        dismissButton = {
            if (theme != ThemeSettings()) {
                TextButton(onClick = { onUpdateTheme { ThemeSettings() } }) {
                    Text("Standard (Bordeauxrot)")
                }
            }
        },
        confirmButton = {
            TextButton(onClick = {
                onTextFieldFocused(false)
                onDismiss()
            }) {
                Text("Fertig")
            }
        },
    )
}

@Composable
private fun PresetChip(
    label: String,
    bgColor: Color,
    accentColor: Color,
    selected: Boolean,
    onClick: () -> Unit,
) {
    val activeColor = MaterialTheme.colorScheme.primary
    val borderColor = if (selected) activeColor else MaterialTheme.colorScheme.outlineVariant
    val container = if (selected) activeColor.copy(alpha = 0.16f) else MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)
    Row(
        Modifier
            .clip(RoundedCornerShape(10.dp))
            .background(container)
            .border(if (selected) 1.5.dp else 1.dp, borderColor, RoundedCornerShape(10.dp))
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 7.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier
                .size(18.dp)
                .clip(CircleShape)
                .background(bgColor)
                .border(1.dp, MaterialTheme.colorScheme.onSurface.copy(alpha = 0.25f), CircleShape),
            contentAlignment = Alignment.Center,
        ) {
            Box(Modifier.size(8.dp).clip(CircleShape).background(accentColor))
        }
        Spacer(Modifier.width(7.dp))
        Text(
            label,
            style = MaterialTheme.typography.labelLarge,
            fontWeight = if (selected) FontWeight.Bold else FontWeight.Medium,
            color = if (selected) activeColor else MaterialTheme.colorScheme.onSurface,
        )
    }
}

@Composable
private fun ThemePreviewStrip(colors: NicheColors) {
    Row(
        Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(MaterialTheme.colorScheme.onSurface.copy(alpha = 0.06f))
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Button(
            onClick = {},
            colors = ButtonDefaults.buttonColors(
                containerColor = colors.accent,
                contentColor = contrastOn(colors.accent),
            ),
            contentPadding = PaddingValues(horizontal = 14.dp, vertical = 6.dp),
            shape = RoundedCornerShape(10.dp),
        ) {
            Text("Akzent", style = MaterialTheme.typography.labelLarge, fontWeight = FontWeight.SemiBold)
        }
        Box(
            Modifier
                .clip(RoundedCornerShape(8.dp))
                .background(colors.secondary)
                .padding(horizontal = 10.dp, vertical = 5.dp),
        ) {
            Text(
                "T1",
                style = MaterialTheme.typography.labelMedium,
                fontWeight = FontWeight.Bold,
                color = contrastOn(colors.secondary),
            )
        }
        LinearProgressIndicator(
            progress = { 0.68f },
            modifier = Modifier.weight(1f).height(8.dp),
            color = colors.accent,
        )
    }
}

@Composable
private fun HexColorRow(
    title: String,
    subtitle: String,
    storedHex: String?,
    resolvedArgb: Long,
    swatches: List<String>,
    onTextFieldFocused: (Boolean) -> Unit,
    onCommit: (String?) -> Unit,
) {
    var text by remember(storedHex) { mutableStateOf(storedHex ?: "") }
    val parsed = HexColor.parse(text)
    val invalid = text.isNotBlank() && parsed == null
    val previewColor = Color(parsed ?: resolvedArgb)

    Column {
        Text(title, style = MaterialTheme.typography.bodyMedium, fontWeight = FontWeight.Medium)
        Text(subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        Spacer(Modifier.height(6.dp))
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            ColorSwatchPreview(previewColor, Modifier.size(34.dp))
            OutlinedTextField(
                value = text,
                onValueChange = { next ->
                    text = next
                    if (next.isBlank()) {
                        onCommit(null)
                    } else {
                        HexColor.normalize(next)?.let(onCommit)
                    }
                },
                modifier = Modifier
                    .weight(1f)
                    .onFocusChanged { onTextFieldFocused(it.isFocused) },
                singleLine = true,
                isError = invalid,
                placeholder = { Text(HexColor.format(resolvedArgb, includeAlphaIfOpaque = false)) },
                supportingText = if (invalid) {
                    { Text("Format: #RRGGBB oder #AARRGGBB") }
                } else {
                    null
                },
            )
            if (storedHex != null || text.isNotBlank()) {
                OutlinedButton(
                    onClick = {
                        text = ""
                        onCommit(null)
                    },
                    contentPadding = PaddingValues(horizontal = 10.dp, vertical = 4.dp),
                ) {
                    Text("Auto")
                }
            }
        }
        Spacer(Modifier.height(6.dp))
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
            for (hex in swatches) {
                val swatchArgb = HexColor.parse(hex) ?: continue
                val isSelected = storedHex != null && storedHex.equals(hex, ignoreCase = true)
                Box(
                    Modifier
                        .size(24.dp)
                        .clip(CircleShape)
                        .background(Color(swatchArgb))
                        .border(
                            width = if (isSelected) 2.5.dp else 1.dp,
                            color = if (isSelected) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurface.copy(alpha = 0.25f),
                            shape = CircleShape,
                        )
                        .clickable {
                            text = hex
                            onCommit(hex)
                        },
                )
            }
        }
    }
}

@Composable
private fun ColorSwatchPreview(color: Color, modifier: Modifier = Modifier) {
    val light = Color(0xFFD8D8D8)
    val dark = Color(0xFF9E9E9E)
    Box(
        modifier
            .clip(CircleShape)
            .border(1.dp, MaterialTheme.colorScheme.outline, CircleShape),
    ) {
        Canvas(Modifier.matchParentSize()) {
            val halfW = size.width / 2f
            val halfH = size.height / 2f
            drawRect(light, size = size)
            drawRect(dark, topLeft = Offset(halfW, 0f), size = Size(halfW, halfH))
            drawRect(dark, topLeft = Offset(0f, halfH), size = Size(halfW, halfH))
            drawRect(color, size = size)
        }
    }
}
