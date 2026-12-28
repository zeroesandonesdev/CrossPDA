package org.crosspda.hub.desktop

import androidx.compose.ui.graphics.Color
import org.crosspda.hub.desktop.ui.skin.NativeDarkColors
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightColors
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.SkinChoice
import org.crosspda.hub.desktop.ui.skin.SkinController
import org.crosspda.hub.desktop.ui.skin.builtInSkin
import org.crosspda.hub.desktop.ui.skin.nativeSkin
import org.crosspda.hub.desktop.ui.skin.windows.AccentPalette
import org.crosspda.hub.desktop.ui.skin.windows.JNA_BOOT_PATH
import org.crosspda.hub.desktop.ui.skin.windows.RegistryValues
import org.crosspda.hub.desktop.ui.skin.windows.SystemLook
import org.crosspda.hub.desktop.ui.skin.windows.abgrColor
import org.crosspda.hub.desktop.ui.skin.windows.accentFrom
import org.crosspda.hub.desktop.ui.skin.windows.contrast
import org.crosspda.hub.desktop.ui.skin.windows.lookFrom
import org.crosspda.hub.desktop.ui.skin.windows.parseAccentPalette
import org.crosspda.hub.desktop.ui.skin.windows.pickSystemFont
import org.crosspda.hub.desktop.ui.skin.windows.readSystemLook
import org.crosspda.hub.desktop.ui.skin.windows.shadesOf
import org.crosspda.hub.desktop.ui.skin.windows.useBundledJnaDispatch
import org.crosspda.hub.desktop.ui.skin.windows.withAccent
import java.io.File
import java.nio.file.Files
import java.util.concurrent.TimeUnit
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertSame
import kotlin.test.assertTrue

// Task 14.3: what the Native skin takes from Windows, tested on Linux through the pure parts.

/** Windows' default blue palette, Light3 .. Dark3. */
private val DEFAULT_BLUE = AccentPalette(
    Color(0xFF99EBFF), Color(0xFF4CC2FF), Color(0xFF0091F8), Color(0xFF0078D4),
    Color(0xFF005FB8), Color(0xFF003E92), Color(0xFF001A68),
)

/** [p] as the registry's 32-byte AccentPalette value (RGBx, eighth colour unused). */
private fun paletteBytes(p: AccentPalette): ByteArray {
    val out = ByteArray(32)
    listOf(p.light3, p.light2, p.light1, p.base, p.dark1, p.dark2, p.dark3, Color(0xFF888888)).forEachIndexed { i, c ->
        out[i * 4] = (c.red * 255 + 0.5f).toInt().toByte()
        out[i * 4 + 1] = (c.green * 255 + 0.5f).toInt().toByte()
        out[i * 4 + 2] = (c.blue * 255 + 0.5f).toInt().toByte()
    }
    return out
}

private fun near(a: Color, b: Color) = kotlin.math.abs(a.red - b.red) < 0.01f && kotlin.math.abs(a.green - b.green) < 0.01f && kotlin.math.abs(a.blue - b.blue) < 0.01f

private fun lightness(c: Color) = (maxOf(c.red, c.green, c.blue) + minOf(c.red, c.green, c.blue)) / 2

class WindowsLookTest {
    private val folders = ArrayList<File>()
    private val controllers = ArrayList<SkinController>()

    @AfterTest
    fun cleanUp() {
        controllers.forEach { it.close() }
        folders.forEach { it.deleteRecursively() }
    }

    @Test
    fun theFullPaletteIsRead() {
        val p = assertNotNull(parseAccentPalette(paletteBytes(DEFAULT_BLUE)))
        assertEquals(DEFAULT_BLUE.toString(), p.toString())
        assertTrue(near(DEFAULT_BLUE.dark1, p.dark1))
    }

    @Test
    fun aShortOrMissingPaletteIsNotUsed() {
        assertNull(parseAccentPalette(null))
        assertNull(parseAccentPalette(ByteArray(27)))
        assertNotNull(parseAccentPalette(paletteBytes(DEFAULT_BLUE).copyOf(28)))
    }

    @Test
    fun theDwmColourIsAbgr() {
        // 0xAABBGGRR: alpha ff, blue d4, green 78, red 00.
        assertTrue(near(Color(0xFF0078D4), abgrColor(0xFFD47800.toInt())))
        assertTrue(near(Color(0xFF102030), abgrColor(0x00302010)))
    }

    @Test
    fun oneColourGivesSevenShadesLightToDark() {
        val base = Color(0xFF0078D4)
        val p = shadesOf(base)
        assertEquals(base, p.base)
        val all = listOf(p.light3, p.light2, p.light1, p.base, p.dark1, p.dark2, p.dark3).map(::lightness)
        assertEquals(all.sortedDescending(), all)
        assertEquals(all.size, all.toSet().size)
        // Close to Windows' own default palette for its default colour.
        for ((mine, theirs) in listOf(p.light2 to DEFAULT_BLUE.light2, p.dark1 to DEFAULT_BLUE.dark1, p.dark2 to DEFAULT_BLUE.dark2)) {
            assertTrue(kotlin.math.abs(lightness(mine) - lightness(theirs)) < 0.03f, "$mine vs $theirs")
        }
        // A grey stays grey; black and white still make distinct shades.
        val grey = shadesOf(Color(0xFF808080))
        assertTrue(near(Color(grey.dark2.red, grey.dark2.red, grey.dark2.red), grey.dark2))
        assertTrue(lightness(shadesOf(Color(0xFF000000)).light1) > 0f)
    }

    @Test
    fun thePaletteWinsOverTheSingleColour() {
        assertTrue(near(DEFAULT_BLUE.dark1, accentFrom(paletteBytes(DEFAULT_BLUE), 0xFF0000FF.toInt())!!.dark1))
        assertTrue(near(Color(0xFFFF0000), accentFrom(null, 0xFF0000FF.toInt())!!.base))
        assertNull(accentFrom(ByteArray(4), null))
    }

    @Test
    fun theDefaultPaletteGivesTheNativeColours() {
        val light = withAccent(NativeLightColors, DEFAULT_BLUE, dark = false)
        assertEquals(NativeLightColors.accent, light.accent)
        assertEquals(NativeLightColors.link, light.link)
        assertEquals(Color(0xFFFFFFFF), light.onAccent)
        assertEquals(light.accent, light.railSelected)
        val dark = withAccent(NativeDarkColors, DEFAULT_BLUE, dark = true)
        assertEquals(DEFAULT_BLUE.light2, dark.accent)
        assertEquals(NativeDarkColors.link, dark.link)
        assertEquals(Color(0xFF000000), dark.onAccent)
        // Everything else is the skin's own.
        assertEquals(NativeLightColors.text, light.text)
        assertEquals(NativeDarkColors.canvas, dark.canvas)
    }

    @Test
    fun anyAccentKeepsTextReadable() {
        for (base in listOf(0xFFFFE100, 0xFF00CC6A, 0xFFE81123, 0xFF767676, 0xFF000000, 0xFFFFFFFF, 0xFF744DA9)) {
            for (dark in listOf(false, true)) {
                val from = if (dark) NativeDarkColors else NativeLightColors
                val c = withAccent(from, shadesOf(Color(base)), dark)
                val where = "accent ${base.toString(16)} dark=$dark"
                assertTrue(contrast(c.onAccent, c.accent) >= 4.5, "onAccent in $where")
                assertTrue(contrast(c.link, c.background) >= 4.5, "link in $where")
                for (back in listOf(c.selected, c.event, c.accentSoft)) {
                    for (text in listOf(c.text, c.secondary, c.faint)) assertTrue(contrast(text, back) >= 4.5, "text on tint in $where")
                }
            }
        }
    }

    @Test
    fun theFontIsTheBestOneInstalled() {
        assertEquals("Segoe UI Variable Text", pickSystemFont { true })
        assertEquals("Segoe UI", pickSystemFont { it == "Segoe UI" })
        assertNull(pickSystemFont { false })
        assertNull(pickSystemFont { error("no fonts") })
        val asked = ArrayList<String>()
        pickSystemFont { asked += it; false }
        assertEquals(listOf("Segoe UI Variable Text", "Segoe UI"), asked)
    }

    @Test
    fun theLookComesFromTheValues() {
        val look = lookFrom(RegistryValues(null, 0xFFD47800.toInt(), 0), installed = { it == "Segoe UI" })
        assertTrue(near(Color(0xFF0078D4), look.accent!!.base))
        assertEquals(true, look.dark)
        assertEquals("Segoe UI", look.font)
        assertEquals(false, lookFrom(RegistryValues(null, null, 1)) { false }.dark)
        assertEquals(SystemLook.None, lookFrom(null) { false })
    }

    @Test
    fun nothingIsReadOutsideWindowsAndFailuresMeanTheDefaults() {
        var reads = 0
        assertSame(SystemLook.None, readSystemLook("Linux", read = { reads++; null }, installed = { true }))
        assertEquals(0, reads)
        assertEquals(SystemLook.None, readSystemLook("Windows 11", read = { throw UnsatisfiedLinkError("no jna") }, installed = { true }))
        assertEquals("Segoe UI Variable Text", readSystemLook("Windows 11", read = { null }, installed = { true }).font)
    }

    @Test
    fun noLookLeavesTheNativeSkinAsItIs() {
        assertSame(NativeLightSkin, nativeSkin(false, SystemLook.None))
        assertSame(NativeDarkSkin, builtInSkin(SkinChoice.Native, true, SystemLook.None))
        // Other skins never take Windows' accent.
        assertSame(LightSkin, builtInSkin(SkinChoice.Light, false, SystemLook(accent = shadesOf(Color(0xFFE81123)))))
    }

    @Test
    fun theControllerReadsTheLookAtStartAndOnActivation() {
        val store = Files.createTempDirectory("hub-look").toFile().also { folders += it }
        var accent = Color(0xFFE81123)
        val skins = SkinController(store, Options(store), readLook = { SystemLook(accent = shadesOf(accent)) }).also { controllers += it }
        skins.start()
        skins.select(SkinChoice.Native)
        skins.awaitIdle()
        val red = skins.skin(false).colors.accent
        assertEquals(shadesOf(Color(0xFFE81123)).dark1, red)
        accent = Color(0xFF00CC6A)
        skins.windowActivated()
        skins.awaitIdle()
        assertEquals(shadesOf(Color(0xFF00CC6A)).dark1, skins.skin(false).colors.accent)
        assertFalse(red == skins.skin(false).colors.accent)
    }

    /** Spec: nothing Windows-only on Linux. A fresh JVM builds the Native skin through the real reader and must not load JNA. */
    @Test
    fun linuxNeverLoadsJna() {
        val java = File(System.getProperty("java.home"), "bin/java").path
        val p = ProcessBuilder(java, "-verbose:class", "-Djava.awt.headless=true", "-cp", System.getProperty("java.class.path"), "org.crosspda.hub.desktop.JnaProbeKt")
            .redirectErrorStream(true).start()
        val out = p.inputStream.bufferedReader().readText()
        assertTrue(p.waitFor(60, TimeUnit.SECONDS))
        assertEquals(0, p.exitValue(), out.takeLast(2000))
        assertTrue("probe done" in out, out.takeLast(2000))
        assertTrue("org.crosspda.hub.desktop.ui.skin.windows.SystemLook" in out, "the probe ran the reader")
        assertFalse("com.sun.jna" in out, out.lines().filter { "jna" in it }.take(5).joinToString("\n"))
        assertFalse("WindowsReader" in out)
        assertFalse("ComFileDialog" in out)
        assertFalse("WindowProcedure" in out, "the window procedure stays unloaded")
        assertTrue("org.crosspda.hub.desktop.AwtFileChooser" in out, "the probe made the file chooser")
    }

    /** 14.6: the packages' jnidispatch.dll is used when it is there; otherwise JNA keeps unpacking its own. */
    @Test
    fun jnaUsesTheBundledDispatchLibraryWhenPresent() {
        val before = System.getProperty(JNA_BOOT_PATH)
        System.clearProperty(JNA_BOOT_PATH)
        try {
            val dir = Files.createTempDirectory("hub-jna").toFile().also { folders += it }
            useBundledJnaDispatch(null)
            assertNull(System.getProperty(JNA_BOOT_PATH))
            useBundledJnaDispatch(dir.path)
            assertNull(System.getProperty(JNA_BOOT_PATH), "no dll, no change")
            File(dir, "jnidispatch.dll").writeBytes(byteArrayOf(0))
            useBundledJnaDispatch(dir.path)
            assertEquals(dir.path, System.getProperty(JNA_BOOT_PATH))
            // Someone's own setting wins.
            System.setProperty(JNA_BOOT_PATH, "elsewhere")
            useBundledJnaDispatch(dir.path)
            assertEquals("elsewhere", System.getProperty(JNA_BOOT_PATH))
        } finally {
            if (before == null) System.clearProperty(JNA_BOOT_PATH) else System.setProperty(JNA_BOOT_PATH, before)
        }
    }
}
