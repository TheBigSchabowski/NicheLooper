package nichelooper.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.unit.dp

@Immutable
data class NicheColors(
    val accent: Color,
    val accentDark: Color,
    val secondary: Color,
    val tertiary: Color,
    val backgroundTop: Color,
    val backgroundBottom: Color,
    val panelAlpha: Float,
    val panelBorder: Color,
    val isDark: Boolean,
)

private fun ResolvedThemeSpec.toNicheColors(): NicheColors = NicheColors(
    accent = Color(accent),
    accentDark = Color(accentDark),
    secondary = Color(secondary),
    tertiary = Color(tertiary),
    backgroundTop = Color(backgroundTop),
    backgroundBottom = Color(backgroundBottom),
    panelAlpha = panelAlpha,
    panelBorder = Color(panelBorder),
    isDark = isDark,
)

val LocalNicheColors = staticCompositionLocalOf {
    ThemeResolver.resolve(ThemeSettings()).toNicheColors()
}

fun contrastOn(color: Color): Color {
    val argb = color.toArgb().toLong() and 0xFFFFFFFFL
    return Color(HexColor.contrastOn(argb))
}

@Composable
fun NicheLooperTheme(theme: ThemeSettings = ThemeSettings(), content: @Composable () -> Unit) {
    val spec = ThemeResolver.resolve(theme)
    val nicheColors = spec.toNicheColors()
    val surfaceColor = Color(spec.surface).copy(alpha = spec.panelAlpha)

    val scheme = if (spec.isDark) {
        darkColorScheme(
            primary = nicheColors.accent,
            onPrimary = Color(spec.onPrimary),
            primaryContainer = nicheColors.accent.copy(alpha = 0.24f),
            onPrimaryContainer = Color(spec.onSurface),
            secondary = nicheColors.secondary,
            onSecondary = Color(spec.onSecondary),
            secondaryContainer = Color(spec.surfaceVariant),
            onSecondaryContainer = Color(spec.onSurface),
            tertiary = nicheColors.tertiary,
            background = Color(spec.background),
            onBackground = Color(spec.onBackground),
            surface = surfaceColor,
            onSurface = Color(spec.onSurface),
            surfaceVariant = Color(spec.surfaceVariant),
            onSurfaceVariant = Color(spec.onSurfaceVariant),
            surfaceContainer = Color(spec.surfaceContainer),
            surfaceContainerHigh = Color(spec.surfaceContainerHigh),
            surfaceContainerHighest = Color(spec.surfaceContainerHighest),
            outline = Color(spec.outline),
            outlineVariant = Color(spec.outlineVariant),
            error = Color(spec.error),
        )
    } else {
        lightColorScheme(
            primary = nicheColors.accent,
            onPrimary = Color(spec.onPrimary),
            primaryContainer = nicheColors.accent.copy(alpha = 0.18f),
            onPrimaryContainer = Color(spec.onSurface),
            secondary = nicheColors.secondary,
            onSecondary = Color(spec.onSecondary),
            secondaryContainer = Color(spec.surfaceVariant),
            onSecondaryContainer = Color(spec.onSurface),
            tertiary = nicheColors.tertiary,
            background = Color(spec.background),
            onBackground = Color(spec.onBackground),
            surface = surfaceColor,
            onSurface = Color(spec.onSurface),
            surfaceVariant = Color(spec.surfaceVariant),
            onSurfaceVariant = Color(spec.onSurfaceVariant),
            surfaceContainer = Color(spec.surfaceContainer),
            surfaceContainerHigh = Color(spec.surfaceContainerHigh),
            surfaceContainerHighest = Color(spec.surfaceContainerHighest),
            outline = Color(spec.outline),
            outlineVariant = Color(spec.outlineVariant),
            error = Color(spec.error),
        )
    }

    CompositionLocalProvider(LocalNicheColors provides nicheColors) {
        MaterialTheme(colorScheme = scheme, content = content)
    }
}

@Composable
fun AppBackdrop(modifier: Modifier = Modifier) {
    val colors = LocalNicheColors.current
    val bg = MaterialTheme.colorScheme.background
    Canvas(modifier.fillMaxSize()) {
        drawRect(Brush.verticalGradient(listOf(colors.backgroundTop, bg, colors.backgroundBottom)))
    }
}

@Composable
fun StudioCard(
    modifier: Modifier = Modifier,
    content: @Composable ColumnScope.() -> Unit,
) {
    val colors = LocalNicheColors.current
    val border = if (colors.panelBorder.alpha > 0f) BorderStroke(1.dp, colors.panelBorder) else null
    Card(
        modifier = modifier.fillMaxWidth(),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surface),
        border = border,
        content = content,
    )
}
