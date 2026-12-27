package nichelooper.ui

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class ThemeColorsTest {

    @Test
    fun `hex parse and format handle 3, 4, 6 and 8 digit hex`() {
        assertEquals(0xFFFF0000L, HexColor.parse("#F00"))
        assertEquals(0xFF2A0B14L, HexColor.parse("#2A0B14"))
        assertEquals(0x80FF7A1AL, HexColor.parse("0x80FF7A1A"))
        assertEquals("#BF2C4E", HexColor.normalize("bf2c4e"))
        assertNull(HexColor.parse("not-hex"))
    }

    @Test
    fun `bordeaux is default preset with dark red palette and valid hex overrides`() {
        val defaultSpec = ThemeResolver.resolve(ThemeSettings())
        assertTrue(defaultSpec.isDark)
        assertEquals(0xFF2A0B14L, defaultSpec.background)
        assertEquals(0xFFBF2C4EL, defaultSpec.accent)
        assertEquals(0xFFE6AC6EL, defaultSpec.secondary)

        val custom = ThemeResolver.resolve(
            ThemeSettings(
                preset = ThemePreset.BORDEAUX,
                backgroundHex = "#101820",
                accentHex = "#FEE715",
            ),
        )
        assertEquals(0xFF101820L, custom.background)
        assertEquals(0xFFFEE715L, custom.accent)
    }

    @Test
    fun `theme settings serialize and parse round-trip`() {
        val original = ThemeSettings(
            preset = ThemePreset.OCEAN,
            backgroundHex = "#120810",
            surfaceHex = "#241120",
            accentHex = "#E63946",
            secondaryHex = "#F4A261",
            surfaceAlpha = 0.75f,
        )
        val parsed = ThemeSettings.parse(original.serialize())
        assertEquals(original.preset, parsed.preset)
        assertEquals(original.backgroundHex, parsed.backgroundHex)
        assertEquals(original.surfaceHex, parsed.surfaceHex)
        assertEquals(original.accentHex, parsed.accentHex)
        assertEquals(original.secondaryHex, parsed.secondaryHex)
        assertNotNull(parsed.surfaceAlpha)
        assertEquals(0.75f, parsed.surfaceAlpha!!, 0.001f)
    }
}
