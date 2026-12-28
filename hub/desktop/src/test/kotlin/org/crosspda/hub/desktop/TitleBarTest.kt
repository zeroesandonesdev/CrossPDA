package org.crosspda.hub.desktop

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.IntRect
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.CloseHover
import org.crosspda.hub.desktop.ui.components.CaptionPart
import org.crosspda.hub.desktop.ui.components.CaptionPointer
import org.crosspda.hub.desktop.ui.components.ClosePressed
import org.crosspda.hub.desktop.ui.components.CustomFrame
import org.crosspda.hub.desktop.ui.components.HOVER_TINT
import org.crosspda.hub.desktop.ui.components.OnClose
import org.crosspda.hub.desktop.ui.components.PRESSED_TINT
import org.crosspda.hub.desktop.ui.components.TitleBar
import org.crosspda.hub.desktop.ui.components.TitleBarGeometry
import org.crosspda.hub.desktop.ui.components.TitleBarGeometryRef
import org.crosspda.hub.desktop.ui.components.WindowControls
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.windows.FrameInputs
import org.crosspda.hub.desktop.ui.skin.windows.FrameKind
import org.crosspda.hub.desktop.ui.skin.windows.FrameOverride
import org.crosspda.hub.desktop.ui.skin.windows.LayerInfo
import org.crosspda.hub.desktop.ui.skin.windows.chooseFrame
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

/** Task 14.8: the frame decision, the title bar's geometry, buttons and drawing. */
@OptIn(ExperimentalTestApi::class)
class TitleBarTest {
    private class Controls : WindowControls {
        override var maximised by mutableStateOf(false)
        val calls = ArrayList<String>()
        override fun minimise() { calls += "minimise" }
        override fun toggleMaximise() { calls += "maximise"; maximised = !maximised }
        override fun close() { calls += "close" }
    }

    private val ok = FrameInputs(
        osName = "Windows 11", windowsBuild = 22631, transparency = true,
        nativeSkin = true, micaOption = true, crashedLastStart = false,
    )
    private val d3d = LayerInfo(transparent = true, renderApi = "DIRECT3D")

    @Test
    fun theFrameDecisionCoversEveryInput() {
        assertEquals(FrameKind.Custom, chooseFrame(ok))
        assertEquals(FrameKind.Custom, chooseFrame(ok, d3d))
        assertEquals(FrameKind.Custom, chooseFrame(ok.copy(windowsBuild = 22621)))
        assertEquals(FrameKind.Custom, chooseFrame(ok, LayerInfo(true, "Direct3D")))
        val normal = listOf(
            "Linux" to ok.copy(osName = "Linux"),
            "Mac" to ok.copy(osName = "Mac OS X"),
            "Windows 10" to ok.copy(windowsBuild = 19045),
            "Windows 11 21H2" to ok.copy(windowsBuild = 22000),
            "unknown build" to ok.copy(windowsBuild = null),
            "transparency off" to ok.copy(transparency = false),
            "transparency unread" to ok.copy(transparency = null),
            "another skin" to ok.copy(nativeSkin = false),
            "native.mica false" to ok.copy(micaOption = false),
            "crashed last start" to ok.copy(crashedLastStart = true),
            "forced normal" to ok.copy(override = FrameOverride.Normal),
            "forced custom on Linux" to ok.copy(osName = "Linux", override = FrameOverride.Custom),
        )
        for ((why, inputs) in normal) {
            assertEquals(FrameKind.Normal, chooseFrame(inputs), why)
            assertEquals(FrameKind.Normal, chooseFrame(inputs, d3d), "$why, shown")
        }
        // Once shown, only a transparent Direct3D layer keeps it.
        assertEquals(FrameKind.Normal, chooseFrame(ok, LayerInfo(transparent = false, renderApi = "DIRECT3D")))
        assertEquals(FrameKind.Normal, chooseFrame(ok, LayerInfo(transparent = true, renderApi = "OPENGL")))
        assertEquals(FrameKind.Normal, chooseFrame(ok, LayerInfo(transparent = true, renderApi = "SOFTWARE")))
        // Forced custom skips the automatic checks, but not Windows, a crashed start or the layer.
        assertEquals(FrameKind.Normal, chooseFrame(FrameInputs("Windows 11", 22631, true, true, true, true, FrameOverride.Custom)))
        val forced = FrameInputs("Windows 10", 19045, false, false, false, false, FrameOverride.Custom)
        assertEquals(FrameKind.Custom, chooseFrame(forced))
        assertEquals(FrameKind.Custom, chooseFrame(forced, d3d))
        assertEquals(FrameKind.Normal, chooseFrame(forced, LayerInfo(false, "DIRECT3D")))

        assertEquals(FrameOverride.Custom, FrameOverride.parse("custom"))
        assertEquals(FrameOverride.Custom, FrameOverride.parse(" Custom "))
        assertEquals(FrameOverride.Normal, FrameOverride.parse("normal"))
        assertEquals(FrameOverride.Auto, FrameOverride.parse(null))
        assertEquals(FrameOverride.Auto, FrameOverride.parse("mica"))
    }

    /** The bar at [density] in a [width] px wide window, with 100 dp of menus; returns the last geometry published. */
    private fun geometryAt(density: Float, width: Int, maximised: Boolean): TitleBarGeometry {
        var geometry: TitleBarGeometry? = null
        runSkikoComposeUiTest(size = Size(width.toFloat(), 200f), density = Density(density)) {
            val controls = Controls().also { it.maximised = maximised }
            setContent {
                HubTheme(skin = NativeLightSkin) {
                    TitleBar("CrossPDA Hub", CustomFrame(controls, onGeometry = { geometry = it })) { Box(Modifier.width(100.dp).height(20.dp)) }
                }
            }
            waitForIdle()
            onNodeWithTag("title-bar-maximise").assertContentDescriptionEquals(if (maximised) "Restore" else "Maximise")
        }
        return assertNotNull(geometry)
    }

    @Test
    fun theGeometryIsInPhysicalPixelsAtEveryScale() {
        for (scale in listOf(1f, 1.25f, 1.5f, 1.75f, 2f)) {
            val w = 1200
            fun px(dp: Int) = Math.round(dp * scale)
            val g = geometryAt(scale, w, maximised = false)
            val h = px(40)
            assertEquals(h, g.captionHeight, "caption at $scale")
            assertEquals(px(4), g.resizeBand, "resize band at $scale")
            assertEquals(IntRect(w - px(46), 0, w, h), g.close, "close at $scale")
            // Each button is rounded to whole pixels on its own, as Compose lays them out.
            val b = px(46)
            assertEquals(IntRect(w - 2 * b, 0, w - b, h), g.maximise, "maximise at $scale")
            assertEquals(IntRect(w - 3 * b, 0, w - 2 * b, h), g.minimise, "minimise at $scale")
            // The icon strip is the 12 dp margin (no icon here); the drag area runs from the menus' end
            // (12 dp + 100 dp of menus) to minimise.
            assertEquals(IntRect(0, 0, px(12), h), g.icon, "icon strip at $scale")
            assertEquals(listOf(IntRect(px(12) + px(100), 0, w - 3 * b, h)), g.drag, "drag at $scale")
            // Every pixel along the bar belongs to exactly one part.
            val parts = listOf(g.icon) + listOf(IntRect(g.icon.right, 0, g.drag.single().left, h)) + g.drag + listOf(g.minimise, g.maximise, g.close)
            for ((a, b) in parts.zipWithNext()) assertEquals(a.right, b.left, "parts meet at $scale")
        }
        // Maximised: no resize band along the top; the rest is the same.
        val max = geometryAt(1.5f, 1200, maximised = true)
        assertEquals(0, max.resizeBand)
        assertEquals(geometryAt(1.5f, 1200, maximised = false).copy(resizeBand = 0), max)
    }

    @Test
    fun theButtonsCallTheWindow() = runSkikoComposeUiTest(size = Size(900f, 100f)) {
        val controls = Controls()
        val seen = ArrayList<TitleBarGeometry>()
        setContent { HubTheme(skin = NativeLightSkin) { TitleBar("CrossPDA Hub", CustomFrame(controls, onGeometry = { seen += it })) {} } }
        waitForIdle()
        onNodeWithTag("title-bar-minimise").assertContentDescriptionEquals("Minimise").performClick()
        onNodeWithTag("title-bar-maximise").performClick()
        waitForIdle()
        onNodeWithTag("title-bar-maximise").assertContentDescriptionEquals("Restore")
        assertEquals(0, seen.last().resizeBand, "maximising publishes again")
        onNodeWithTag("title-bar-maximise").performClick()
        onNodeWithTag("title-bar-close").assertContentDescriptionEquals("Close").performClick()
        assertEquals(listOf("minimise", "maximise", "maximise", "close"), controls.calls)
    }

    private fun near(a: Color, b: Color) =
        kotlin.math.abs(a.red - b.red) < 0.02f && kotlin.math.abs(a.green - b.green) < 0.02f && kotlin.math.abs(a.blue - b.blue) < 0.02f

    private fun over(top: Color, under: Color): Color {
        val a = top.alpha
        return Color(top.red * a + under.red * (1 - a), top.green * a + under.green * (1 - a), top.blue * a + under.blue * (1 - a))
    }

    /** Light and dark: the bar on the canvas, a hovered button's tint, close red with a white cross, the glyphs in the text colour. */
    @Test
    fun theBarDrawsInLightAndDark() {
        for (skin in listOf(NativeLightSkin, NativeDarkSkin)) runSkikoComposeUiTest(size = Size(900f, 100f)) {
            val c = skin.colors
            setContent { HubTheme(skin = skin) { TitleBar("CrossPDA Hub", CustomFrame(Controls())) {} } }
            waitForIdle()
            fun pixels(tag: String) = onNodeWithTag(tag).captureToImage().toPixelMap()
            // Pixels nearer [color] than [back] (the glyphs' lines are 1 px, partly smoothed).
            fun inks(tag: String, color: Color, back: Color = c.canvas): Int {
                val p = pixels(tag)
                fun dist(a: Color, b: Color) = kotlin.math.abs(a.red - b.red) + kotlin.math.abs(a.green - b.green) + kotlin.math.abs(a.blue - b.blue)
                return (0 until p.width).sumOf { x -> (0 until p.height).count { y -> dist(p[x, y], color) < dist(p[x, y], back) } }
            }
            val name = if (skin.dark) "dark" else "light"
            val bar = pixels("title-bar")
            assertTrue(near(bar[bar.width / 2, 2], c.canvas), "canvas in $name")
            for (b in listOf("minimise", "maximise", "close")) {
                val p = pixels("title-bar-$b")
                assertTrue(near(p[2, 2], c.canvas), "$b at rest in $name: ${p[2, 2]}")
                assertTrue(inks("title-bar-$b", c.text) > 4, "$b glyph in the text colour in $name")
            }
            onNodeWithTag("title-bar-minimise").performMouseInput { moveTo(center) }
            waitForIdle()
            val hovered = pixels("title-bar-minimise")
            assertTrue(near(hovered[2, 2], over(c.text.copy(alpha = HOVER_TINT), c.canvas)), "hovered minimise in $name: ${hovered[2, 2]}")
            onNodeWithTag("title-bar-close").performMouseInput { moveTo(center) }
            waitForIdle()
            val close = pixels("title-bar-close")
            assertTrue(near(close[2, 2], CloseHover), "close red in $name: ${close[2, 2]}")
            assertTrue(inks("title-bar-close", OnClose, CloseHover) > 4, "white cross on red in $name")
        }
    }

    /** WCAG 4.5:1 for the bar's text and glyphs, close's white on red included (also pressed, over either canvas). */
    @Test
    fun theBarHasEnoughContrast() {
        fun lin(v: Float) = if (v <= 0.04045f) v / 12.92 else Math.pow((v + 0.055) / 1.055, 2.4)
        fun lum(c: Color) = 0.2126 * lin(c.red) + 0.7152 * lin(c.green) + 0.0722 * lin(c.blue)
        fun ratio(a: Color, b: Color): Double {
            val (hi, lo) = listOf(lum(a), lum(b)).sortedDescending()
            return (hi + 0.05) / (lo + 0.05)
        }
        val low = ArrayList<String>()
        fun check(what: String, fg: Color, bg: Color) {
            val r = ratio(fg, bg)
            if (r < 4.5) low += "$what: ${"%.2f".format(r)}"
        }
        for (skin: Skin in listOf(NativeLightSkin, NativeDarkSkin)) {
            val c = skin.colors
            val n = if (skin.dark) "dark" else "light"
            check("$n white on close hover", OnClose, over(CloseHover, c.canvas))
            check("$n white on close pressed", OnClose, over(ClosePressed, c.canvas))
            check("$n title and glyphs on canvas", c.text, c.canvas)
            check("$n glyphs on hover", c.text, over(c.text.copy(alpha = HOVER_TINT), c.canvas))
            check("$n glyphs on pressed", c.text, over(c.text.copy(alpha = PRESSED_TINT), c.canvas))
            // An inactive window dims the title and the glyphs at rest; hovered they are full strength.
            check("$n inactive title and glyphs on canvas", c.faint, c.canvas)
        }
        assertTrue(ratio(OnClose, CloseHover) > 5.5, "white on #C42B1C is 5.6:1")
        assertTrue(low.isEmpty(), low.joinToString("\n"))
    }

    @Test
    fun theGeometryRefHandsOverTheLatest() {
        val ref = TitleBarGeometryRef()
        kotlin.test.assertNull(ref.value)
        val g = geometryAt(1f, 800, maximised = false)
        val t = Thread { ref.value = g }
        t.start(); t.join()
        assertEquals(g, ref.value)
    }

    /** 14.9: hover and press reported by Windows (the window procedure) draw like Compose's own. */
    @Test
    fun windowsPointerStateDrawsTheButtons() {
        for (skin in listOf(NativeLightSkin, NativeDarkSkin)) runSkikoComposeUiTest(size = Size(900f, 100f)) {
            val c = skin.colors
            val pointer = CaptionPointer()
            setContent { HubTheme(skin = skin) { TitleBar("CrossPDA Hub", CustomFrame(Controls(), pointer = pointer)) {} } }
            waitForIdle()
            fun corner(tag: String) = onNodeWithTag(tag).captureToImage().toPixelMap()[2, 2]
            assertTrue(near(corner("title-bar-close"), c.canvas))
            pointer.hovered = CaptionPart.Close
            waitForIdle()
            assertTrue(near(corner("title-bar-close"), CloseHover), "close hovered by Windows")
            pointer.hovered = CaptionPart.Maximise
            pointer.pressed = CaptionPart.Maximise
            waitForIdle()
            assertTrue(near(corner("title-bar-close"), c.canvas), "close back at rest")
            assertTrue(near(corner("title-bar-maximise"), over(c.text.copy(alpha = PRESSED_TINT), c.canvas)), "maximise pressed by Windows")
            pointer.hovered = null
            pointer.pressed = null
            waitForIdle()
            assertTrue(near(corner("title-bar-maximise"), c.canvas))
        }
    }
}
