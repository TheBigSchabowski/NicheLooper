package nichelooper.ui

import java.io.File
import kotlin.math.max
import kotlin.math.min
import kotlin.math.pow
import kotlin.math.roundToInt
import nichelooper.platform.Platform
import nichelooper.platform.UserDirs

/**
 * Hex colour parsing, formatting, and WCAG contrast / alpha-compositing utilities
 * (ported from Widder's theme engine).
 */
object HexColor {

    /**
     * Parses a hex colour string into a 32-bit ARGB [Long] (`0xAARRGGBB`).
     * Supports `#RGB`, `#ARGB`, `#RRGGBB`, `#AARRGGBB`, with optional `#` or `0x` prefix.
     */
    fun parse(input: String): Long? {
        val trimmed = input.trim()
        val raw = when {
            trimmed.startsWith("#") -> trimmed.substring(1)
            trimmed.startsWith("0x", ignoreCase = true) -> trimmed.substring(2)
            else -> trimmed
        }
        if (raw.isEmpty() || raw.any { it.digitToIntOrNull(16) == null }) return null
        return when (raw.length) {
            3 -> {
                val r = raw[0].digitToInt(16) * 17L
                val g = raw[1].digitToInt(16) * 17L
                val b = raw[2].digitToInt(16) * 17L
                (0xFFL shl 24) or (r shl 16) or (g shl 8) or b
            }
            4 -> {
                val a = raw[0].digitToInt(16) * 17L
                val r = raw[1].digitToInt(16) * 17L
                val g = raw[2].digitToInt(16) * 17L
                val b = raw[3].digitToInt(16) * 17L
                (a shl 24) or (r shl 16) or (g shl 8) or b
            }
            6 -> 0xFF000000L or raw.toLong(16)
            8 -> raw.toLong(16)
            else -> null
        }
    }

    /** Formats a 32-bit ARGB [Long] as uppercase `#RRGGBB` or `#AARRGGBB`. */
    fun format(argb: Long, includeAlphaIfOpaque: Boolean = false): String {
        val a = alpha(argb)
        val r = red(argb)
        val g = green(argb)
        val b = blue(argb)
        fun hex2(v: Int): String = v.toString(16).uppercase().padStart(2, '0')
        return if (a == 255 && !includeAlphaIfOpaque) {
            "#${hex2(r)}${hex2(g)}${hex2(b)}"
        } else {
            "#${hex2(a)}${hex2(r)}${hex2(g)}${hex2(b)}"
        }
    }

    fun normalize(input: String): String? = parse(input)?.let { format(it) }

    fun alpha(argb: Long): Int = ((argb ushr 24) and 0xFFL).toInt()
    fun red(argb: Long): Int = ((argb ushr 16) and 0xFFL).toInt()
    fun green(argb: Long): Int = ((argb ushr 8) and 0xFFL).toInt()
    fun blue(argb: Long): Int = (argb and 0xFFL).toInt()

    fun argb(a: Int, r: Int, g: Int, b: Int): Long =
        ((a.coerceIn(0, 255).toLong() shl 24) or
            (r.coerceIn(0, 255).toLong() shl 16) or
            (g.coerceIn(0, 255).toLong() shl 8) or
            b.coerceIn(0, 255).toLong())

    fun withAlpha(argb: Long, alphaFloat: Float): Long {
        val a = (alphaFloat.coerceIn(0f, 1f) * 255f).roundToInt()
        return (argb and 0x00FFFFFFL) or (a.toLong() shl 24)
    }

    fun opaque(argb: Long): Long = argb or 0xFF000000L

    fun mix(a: Long, b: Long, t: Float): Long {
        val k = t.coerceIn(0f, 1f)
        val r = (red(a) + (red(b) - red(a)) * k).roundToInt()
        val g = (green(a) + (green(b) - green(a)) * k).roundToInt()
        val bl = (blue(a) + (blue(b) - blue(a)) * k).roundToInt()
        return argb(255, r, g, bl)
    }

    fun alphaComposite(fg: Long, bg: Long): Long {
        val a = alpha(fg) / 255f
        val r = (red(fg) * a + red(bg) * (1f - a)).roundToInt()
        val g = (green(fg) * a + green(bg) * (1f - a)).roundToInt()
        val b = (blue(fg) * a + blue(bg) * (1f - a)).roundToInt()
        return argb(255, r, g, b)
    }

    fun relativeLuminance(argb: Long): Double {
        fun channel(c: Int): Double {
            val s = c / 255.0
            return if (s <= 0.03928) s / 12.92 else ((s + 0.055) / 1.055).pow(2.4)
        }
        return 0.2126 * channel(red(argb)) + 0.7152 * channel(green(argb)) + 0.0722 * channel(blue(argb))
    }

    fun contrastRatio(a: Long, b: Long): Double {
        val l1 = relativeLuminance(a)
        val l2 = relativeLuminance(b)
        val hi = max(l1, l2)
        val lo = min(l1, l2)
        return (hi + 0.05) / (lo + 0.05)
    }

    private const val LIGHT_TEXT = 0xFFFFFFFFL
    private const val DARK_TEXT = 0xFF1E1410L

    fun isDark(argb: Long): Boolean =
        contrastRatio(argb, LIGHT_TEXT) >= contrastRatio(argb, DARK_TEXT)

    fun contrastOn(bgArgb: Long): Long =
        if (contrastRatio(bgArgb, LIGHT_TEXT) >= contrastRatio(bgArgb, DARK_TEXT)) LIGHT_TEXT else DARK_TEXT
}

enum class ThemePreset(val label: String) {
    BORDEAUX("Bordeauxrot"),
    DARK("Dunkel"),
    OCEAN("Mitternacht"),
    FOREST("Wald"),
    FIRE("Feuer"),
    LIGHT("Hell"),
}

data class ThemeSettings(
    val preset: ThemePreset = ThemePreset.BORDEAUX,
    val backgroundHex: String? = null,
    val surfaceHex: String? = null,
    val accentHex: String? = null,
    val secondaryHex: String? = null,
    val surfaceAlpha: Float? = null,
) {
    fun serialize(): String = buildString {
        appendLine("# NicheLooper theme settings")
        appendLine("preset=${preset.name}")
        backgroundHex?.let { appendLine("backgroundHex=$it") }
        surfaceHex?.let { appendLine("surfaceHex=$it") }
        accentHex?.let { appendLine("accentHex=$it") }
        secondaryHex?.let { appendLine("secondaryHex=$it") }
        surfaceAlpha?.let { appendLine("surfaceAlpha=$it") }
    }

    companion object {
        fun parse(text: String?): ThemeSettings {
            if (text.isNullOrBlank()) return ThemeSettings()
            var out = ThemeSettings()
            for (rawLine in text.lineSequence()) {
                val line = rawLine.trim()
                if (line.isEmpty() || line.startsWith("#")) continue
                val eq = line.indexOf('=')
                if (eq <= 0) continue
                val k = line.substring(0, eq).trim()
                val v = line.substring(eq + 1).trim()
                when (k) {
                    "preset" -> ThemePreset.entries.firstOrNull { it.name == v }?.let {
                        out = out.copy(preset = it)
                    }
                    "backgroundHex" -> HexColor.normalize(v)?.let { out = out.copy(backgroundHex = it) }
                    "surfaceHex" -> HexColor.normalize(v)?.let { out = out.copy(surfaceHex = it) }
                    "accentHex" -> HexColor.normalize(v)?.let { out = out.copy(accentHex = it) }
                    "secondaryHex" -> HexColor.normalize(v)?.let { out = out.copy(secondaryHex = it) }
                    "surfaceAlpha" -> v.toFloatOrNull()?.let {
                        out = out.copy(surfaceAlpha = it.coerceIn(0.20f, 1.00f))
                    }
                }
            }
            return out
        }
    }
}

data class ResolvedThemeSpec(
    val isDark: Boolean,
    val background: Long,
    val backgroundTop: Long,
    val backgroundBottom: Long,
    val onBackground: Long,
    val surface: Long,
    val effectiveSurface: Long,
    val onSurface: Long,
    val onSurfaceVariant: Long,
    val surfaceVariant: Long,
    val surfaceContainer: Long,
    val surfaceContainerHigh: Long,
    val surfaceContainerHighest: Long,
    val outline: Long,
    val outlineVariant: Long,
    val panelAlpha: Float,
    val panelBorder: Long,
    val accent: Long,
    val accentDark: Long,
    val onPrimary: Long,
    val secondary: Long,
    val secondaryDark: Long,
    val onSecondary: Long,
    val tertiary: Long,
    val error: Long,
)

object ThemeResolver {

    private data class PresetBase(
        val background: Long,
        val backgroundTop: Long,
        val backgroundBottom: Long,
        val surface: Long,
        val panelAlpha: Float,
        val panelBorder: Long,
        val accent: Long,
        val accentDark: Long,
        val secondary: Long,
        val secondaryDark: Long,
        val tertiary: Long,
    )

    private val BORDEAUX_BASE = PresetBase(
        background = 0xFF2A0B14L,
        backgroundTop = 0xFF4E1324L,
        backgroundBottom = 0xFF19050BL,
        surface = 0xFF3E1321L,
        panelAlpha = 0.88f,
        panelBorder = 0x55B84B69L,
        accent = 0xFFBF2C4EL,
        accentDark = 0xFF941C38L,
        secondary = 0xFFE6AC6EL,
        secondaryDark = 0xFFB57E42L,
        tertiary = 0xFFC87FA8L,
    )

    private val DARK_BASE = PresetBase(
        background = 0xFF16141AL,
        backgroundTop = 0xFF28201CL,
        backgroundBottom = 0xFF162223L,
        surface = 0xFF211E26L,
        panelAlpha = 1.0f,
        panelBorder = 0x33FFFFFFL,
        accent = 0xFFF2A541L,
        accentDark = 0xFFB8741AL,
        secondary = 0xFF3FB8A6L,
        secondaryDark = 0xFF1F8A7AL,
        tertiary = 0xFF9B6DD6L,
    )

    private val LIGHT_BASE = PresetBase(
        background = 0xFFF8F5F0L,
        backgroundTop = 0xFFFDF6ECL,
        backgroundBottom = 0xFFEEF6F4L,
        surface = 0xFFFFFFFFL,
        panelAlpha = 1.0f,
        panelBorder = 0x22000000L,
        accent = 0xFFB8741AL,
        accentDark = 0xFF8C560EL,
        secondary = 0xFF1F8A7AL,
        secondaryDark = 0xFF14665AL,
        tertiary = 0xFF7E52BDL,
    )

    private val FIRE_BASE = PresetBase(
        background = 0xFFEB6E1FL,
        backgroundTop = 0xFFFFA147L,
        backgroundBottom = 0xFFC2450AL,
        surface = 0xFFFFF2E4L,
        panelAlpha = 0.40f,
        panelBorder = 0x66FFF4E6L,
        accent = 0xFFB03600L,
        accentDark = 0xFF8A2800L,
        secondary = 0xFF9C1F1BL,
        secondaryDark = 0xFF7A1411L,
        tertiary = 0xFF7D3308L,
    )

    private val OCEAN_BASE = PresetBase(
        background = 0xFF0E1726L,
        backgroundTop = 0xFF182C4AL,
        backgroundBottom = 0xFF080F1AL,
        surface = 0xFF16243AL,
        panelAlpha = 0.90f,
        panelBorder = 0x444B82C4L,
        accent = 0xFF3B98F0L,
        accentDark = 0xFF1F6EC0L,
        secondary = 0xFF35C4B5L,
        secondaryDark = 0xFF1E8F83L,
        tertiary = 0xFF9280EDL,
    )

    private val FOREST_BASE = PresetBase(
        background = 0xFF0E1D17L,
        backgroundTop = 0xFF1A382BL,
        backgroundBottom = 0xFF08120EL,
        surface = 0xFF182D24L,
        panelAlpha = 0.90f,
        panelBorder = 0x444C9973L,
        accent = 0xFF3FA86CL,
        accentDark = 0xFF287D4CL,
        secondary = 0xFFDBA644L,
        secondaryDark = 0xFFA67822L,
        tertiary = 0xFF5DA9C7L,
    )

    fun resolve(settings: ThemeSettings): ResolvedThemeSpec {
        val base = when (settings.preset) {
            ThemePreset.BORDEAUX -> BORDEAUX_BASE
            ThemePreset.DARK -> DARK_BASE
            ThemePreset.LIGHT -> LIGHT_BASE
            ThemePreset.FIRE -> FIRE_BASE
            ThemePreset.OCEAN -> OCEAN_BASE
            ThemePreset.FOREST -> FOREST_BASE
        }

        val parsedBg = settings.backgroundHex?.let(HexColor::parse)
        val parsedSurface = settings.surfaceHex?.let(HexColor::parse)
        val parsedAccent = settings.accentHex?.let(HexColor::parse)?.let(HexColor::opaque)
        val parsedSecondary = settings.secondaryHex?.let(HexColor::parse)?.let(HexColor::opaque)

        val bg: Long
        val bgTop: Long
        val bgBottom: Long
        var panelAlpha = base.panelAlpha

        if (parsedBg != null) {
            val bgAlpha = HexColor.alpha(parsedBg)
            bg = if (bgAlpha < 255) HexColor.alphaComposite(parsedBg, base.background) else parsedBg
            bgTop = if (HexColor.isDark(bg)) HexColor.mix(bg, 0xFFFFFFFFL, 0.08f) else HexColor.mix(bg, 0xFFFFFFFFL, 0.14f)
            bgBottom = HexColor.mix(bg, 0xFF000000L, 0.16f)
            if (bgAlpha < 255 && settings.surfaceAlpha == null) {
                panelAlpha = (0.35f + 0.57f * (bgAlpha / 255f)).coerceIn(0.35f, 0.92f)
            }
        } else {
            bg = base.background
            bgTop = base.backgroundTop
            bgBottom = base.backgroundBottom
        }

        val surface = when {
            parsedSurface != null -> {
                val sAlpha = HexColor.alpha(parsedSurface)
                if (sAlpha < 255 && settings.surfaceAlpha == null) {
                    panelAlpha = (sAlpha / 255f).coerceIn(0.2f, 1.0f)
                }
                HexColor.opaque(parsedSurface)
            }
            parsedBg != null -> {
                if (HexColor.isDark(bg)) {
                    HexColor.mix(bg, 0xFFFFFFFFL, 0.10f)
                } else {
                    val lum = HexColor.relativeLuminance(bg)
                    if (lum > 0.72) HexColor.mix(bg, 0xFFFFFFFFL, 0.85f) else HexColor.mix(bg, 0xFFFFFFFFL, 0.55f)
                }
            }
            else -> base.surface
        }

        if (settings.surfaceAlpha != null) {
            panelAlpha = settings.surfaceAlpha.coerceIn(0.2f, 1.0f)
        }

        val accent = parsedAccent ?: base.accent
        val accentDark = if (parsedAccent != null) HexColor.mix(accent, 0xFF000000L, 0.25f) else base.accentDark
        val secondary = parsedSecondary ?: base.secondary
        val secondaryDark = if (parsedSecondary != null) HexColor.mix(secondary, 0xFF000000L, 0.25f) else base.secondaryDark

        val effectiveSurface = if (panelAlpha < 0.999f) {
            HexColor.alphaComposite(HexColor.withAlpha(surface, panelAlpha), bg)
        } else {
            surface
        }

        val isDark = HexColor.isDark(bg)
        val onBackground = HexColor.contrastOn(bg)
        val onSurface = HexColor.contrastOn(effectiveSurface)
        val onSurfaceVariant = HexColor.mix(onSurface, effectiveSurface, 0.30f)

        val surfaceVariant = if (HexColor.isDark(effectiveSurface)) {
            HexColor.mix(effectiveSurface, 0xFFFFFFFFL, 0.08f)
        } else {
            HexColor.mix(effectiveSurface, 0xFF000000L, 0.06f)
        }
        val surfaceContainer = HexColor.mix(effectiveSurface, bg, 0.25f)
        val surfaceContainerHigh = if (HexColor.isDark(effectiveSurface)) {
            HexColor.mix(effectiveSurface, 0xFFFFFFFFL, 0.05f)
        } else {
            HexColor.mix(effectiveSurface, 0xFFFFFFFFL, 0.35f)
        }
        val surfaceContainerHighest = if (HexColor.isDark(effectiveSurface)) {
            HexColor.mix(effectiveSurface, 0xFFFFFFFFL, 0.10f)
        } else {
            HexColor.mix(effectiveSurface, 0xFF000000L, 0.08f)
        }

        val outline = HexColor.mix(onSurface, effectiveSurface, 0.55f)
        val outlineVariant = HexColor.mix(onSurface, effectiveSurface, 0.78f)

        val panelBorder = when {
            base.panelBorder != 0L && parsedSurface == null && parsedBg == null -> base.panelBorder
            panelAlpha < 0.99f -> HexColor.withAlpha(onSurface, 0.20f)
            else -> HexColor.withAlpha(onSurface, 0.14f)
        }

        val error = if (HexColor.isDark(effectiveSurface)) 0xFFE5484DL else 0xFFC62E33L

        return ResolvedThemeSpec(
            isDark = isDark,
            background = bg,
            backgroundTop = bgTop,
            backgroundBottom = bgBottom,
            onBackground = onBackground,
            surface = surface,
            effectiveSurface = effectiveSurface,
            onSurface = onSurface,
            onSurfaceVariant = onSurfaceVariant,
            surfaceVariant = surfaceVariant,
            surfaceContainer = surfaceContainer,
            surfaceContainerHigh = surfaceContainerHigh,
            surfaceContainerHighest = surfaceContainerHighest,
            outline = outline,
            outlineVariant = outlineVariant,
            panelAlpha = panelAlpha,
            panelBorder = panelBorder,
            accent = accent,
            accentDark = accentDark,
            onPrimary = HexColor.contrastOn(accent),
            secondary = secondary,
            secondaryDark = secondaryDark,
            onSecondary = HexColor.contrastOn(secondary),
            tertiary = base.tertiary,
            error = error,
        )
    }
}

object ThemeStore {
    private val file: File =
        if (Platform.isMac) {
            File(System.getProperty("user.home"), "Library/Application Support/NicheLooper/theme.properties")
        } else {
            File(UserDirs.dataHome(), "NicheLooper/theme.properties")
        }

    fun load(): ThemeSettings =
        runCatching { ThemeSettings.parse(file.takeIf { it.isFile }?.readText()) }
            .getOrDefault(ThemeSettings())

    fun save(settings: ThemeSettings): Boolean = runCatching {
        val dir = file.parentFile
        if (dir != null && !dir.isDirectory) dir.mkdirs()
        file.writeText(settings.serialize())
        true
    }.getOrDefault(false)
}
