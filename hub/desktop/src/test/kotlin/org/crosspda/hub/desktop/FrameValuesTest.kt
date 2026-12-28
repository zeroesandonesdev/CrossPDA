package org.crosspda.hub.desktop

import androidx.compose.ui.unit.IntRect
import org.crosspda.hub.desktop.ui.components.CaptionPart
import org.crosspda.hub.desktop.ui.components.TitleBarGeometry
import org.crosspda.hub.desktop.ui.components.titleBarGeometry
import org.crosspda.hub.desktop.ui.skin.windows.FrameOverride
import java.io.File
import java.nio.file.Files
import kotlin.math.roundToInt
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Task 14.9: the window procedure's decisions, without JNA. */
class FrameValuesTest {
    private val folders = ArrayList<File>()

    @AfterTest
    fun cleanUp() = folders.forEach { it.deleteRecursively() }

    /** The bar as TitleBar lays it out at [scale] in a [width] px window: icon strip 40 dp, menus 200 dp. */
    private fun bar(scale: Float, width: Int, maximised: Boolean): TitleBarGeometry {
        fun px(dp: Int) = (dp * scale).roundToInt()
        val h = px(40)
        val b = px(46)
        return titleBarGeometry(
            captionHeight = h, iconEnd = px(40), dragStart = px(240),
            minimise = IntRect(width - 3 * b, 0, width - 2 * b, h), maximise = IntRect(width - 2 * b, 0, width - b, h),
            close = IntRect(width - b, 0, width, h), density = scale, maximised = maximised,
        )
    }

    @Test
    fun hitTestFollowsTheGeometryAtEveryScale() {
        for (scale in listOf(1f, 1.25f, 1.5f, 2f)) {
            fun px(dp: Int) = (dp * scale).roundToInt()
            val w = 1600
            val g = bar(scale, w, maximised = false)
            val band = g.resizeBand
            val corner = g.captionHeight / 4
            val at = "at $scale"
            // The resize band comes first, over everything, with corners at both ends.
            assertEquals(Ht.TOPLEFT, hitTest(g, 0, 0, false), at)
            assertEquals(Ht.TOPLEFT, hitTest(g, corner - 1, band - 1, false), at)
            assertEquals(Ht.TOP, hitTest(g, corner, 0, false), at)
            assertEquals(Ht.TOP, hitTest(g, px(500), band - 1, false), at)
            assertEquals(Ht.TOP, hitTest(g, g.maximise.left + 2, 0, false), at)
            assertEquals(Ht.TOPRIGHT, hitTest(g, w - corner, 0, false), at)
            assertEquals(Ht.TOPRIGHT, hitTest(g, w - 1, band - 1, false), at)
            // Below it, the parts.
            val y = band + 1
            assertEquals(Ht.SYSMENU, hitTest(g, px(20), y, false), at)
            assertEquals(Ht.CLIENT, hitTest(g, px(100), y, false), "the menus are Compose's $at")
            assertEquals(Ht.CAPTION, hitTest(g, px(240), y, false), at)
            assertEquals(Ht.CAPTION, hitTest(g, g.minimise.left - 1, g.captionHeight - 1, false), at)
            assertEquals(Ht.MINBUTTON, hitTest(g, g.minimise.left, y, false), at)
            assertEquals(Ht.MAXBUTTON, hitTest(g, g.maximise.left, y, false), at)
            assertEquals(Ht.MAXBUTTON, hitTest(g, g.maximise.right - 1, g.captionHeight - 1, false), at)
            assertEquals(Ht.CLOSE, hitTest(g, g.close.left, y, false), at)
            assertEquals(Ht.CLOSE, hitTest(g, w - 1, y, false), at)
            // Under the bar, and outside it, is the client.
            assertEquals(Ht.CLIENT, hitTest(g, px(500), g.captionHeight, false), at)
            assertEquals(Ht.CLIENT, hitTest(g, px(500), -1, false), at)

            // Maximised: no band, so the top row is the parts themselves.
            val m = bar(scale, w, maximised = true)
            assertEquals(Ht.SYSMENU, hitTest(m, 0, 0, true), at)
            assertEquals(Ht.CAPTION, hitTest(m, px(500), 0, true), at)
            assertEquals(Ht.MAXBUTTON, hitTest(m, m.maximise.left + 2, 0, true), at)
            assertEquals(Ht.CLOSE, hitTest(m, w - 1, 0, true), at)
            // Windows says maximised before the bar has republished: no band either.
            assertEquals(Ht.CAPTION, hitTest(g, px(500), 0, true), at)
        }
    }

    @Test
    fun lParamPointsAreSigned() {
        fun lp(x: Int, y: Int) = ((y.toLong() and 0xFFFF) shl 16) or (x.toLong() and 0xFFFF)
        assertEquals(100, lParamX(lp(100, 200)))
        assertEquals(200, lParamY(lp(100, 200)))
        // A screen left of and above the main one.
        assertEquals(-1920, lParamX(lp(-1920, -5)))
        assertEquals(-5, lParamY(lp(-1920, -5)))
        // Bits above 32 (a 64-bit LPARAM) don't matter.
        assertEquals(7, lParamX(lp(7, 9) or (0x12345678L shl 32)))
        assertEquals(9, lParamY(lp(7, 9) or (0x12345678L shl 32)))
    }

    @Test
    fun buttonsMenuAndCommands() {
        assertEquals(CaptionPart.Minimise, captionPart(Ht.MINBUTTON))
        assertEquals(CaptionPart.Maximise, captionPart(Ht.MAXBUTTON))
        assertEquals(CaptionPart.Close, captionPart(Ht.CLOSE))
        for (other in listOf(Ht.CLIENT, Ht.CAPTION, Ht.SYSMENU, Ht.TOP, Ht.NOWHERE, Ht.TRANSPARENT)) assertNull(captionPart(other))
        assertEquals(Sc.MINIMIZE, systemCommandFor(CaptionPart.Minimise, false))
        assertEquals(Sc.MAXIMIZE, systemCommandFor(CaptionPart.Maximise, false))
        assertEquals(Sc.RESTORE, systemCommandFor(CaptionPart.Maximise, true))
        assertEquals(Sc.CLOSE, systemCommandFor(CaptionPart.Close, true))
        assertEquals(mapOf(Sc.RESTORE to false, Sc.MOVE to true, Sc.SIZE to true, Sc.MINIMIZE to true, Sc.MAXIMIZE to true, Sc.CLOSE to true), systemMenuStates(false))
        assertEquals(mapOf(Sc.RESTORE to true, Sc.MOVE to false, Sc.SIZE to false, Sc.MINIMIZE to true, Sc.MAXIMIZE to false, Sc.CLOSE to true), systemMenuStates(true))
        // The low four bits of a WM_SYSCOMMAND are the system's own.
        assertEquals(Sc.KEYMENU, (Sc.KEYMENU or 0x3) and Sc.MASK)
    }

    @Test
    fun theCaptionIsTakenOffAndMaximisedInsetsAdded() {
        // The default procedure left 8 px sides and bottom and a 31 px caption at 100 %.
        val after = ClientRect(108, 131, 1092, 892)
        assertEquals(ClientRect(108, 100, 1092, 892), captionlessClient(100, after, maximised = false, frame = 8, autoHide = setOf(Win.ABE_BOTTOM)))
        // Maximised at 150 %: the window sits 11 px off each screen edge (SM_CYFRAME 7 + padded border 4 at 144 dpi, say).
        val max = ClientRect(0, 34, 1920, 1032)
        assertEquals(ClientRect(0, 0, 1920, 1032), captionlessClient(-11, max, maximised = true, frame = 11, autoHide = emptySet()))
        // An auto-hiding taskbar keeps a 1 px gap on its edge.
        assertEquals(ClientRect(0, 0, 1920, 1031), captionlessClient(-11, max, true, 11, setOf(Win.ABE_BOTTOM)))
        assertEquals(ClientRect(0, 1, 1920, 1032), captionlessClient(-11, max, true, 11, setOf(Win.ABE_TOP)))
        assertEquals(ClientRect(1, 0, 1919, 1032), captionlessClient(-11, max, true, 11, setOf(Win.ABE_LEFT, Win.ABE_RIGHT)))
    }

    @Test
    fun onlyAnAskedForStartUsesTheCustomFrameAndACrashTurnsItOffOnce() {
        val folder = Files.createTempDirectory("hub-frame").toFile().also { folders += it }
        val marker = File(folder, FRAME_START_MARKER)
        assertFalse(customFrameThisStart(FrameOverride.Auto, "Windows 11", marker), "not asked for: 14.10 turns it on")
        assertFalse(marker.exists())
        assertFalse(customFrameThisStart(FrameOverride.Normal, "Windows 11", marker))
        assertFalse(customFrameThisStart(FrameOverride.Custom, "Linux", marker), "never off Windows")
        assertFalse(marker.exists())
        assertTrue(customFrameThisStart(FrameOverride.Custom, "Windows 11", marker))
        assertTrue(marker.exists(), "marked until the frame draws")
        // That start crashed before drawing: the next one is normal and clears the mark; the one after tries again.
        assertFalse(customFrameThisStart(FrameOverride.Custom, "Windows 11", marker))
        assertFalse(marker.exists())
        assertTrue(customFrameThisStart(FrameOverride.Custom, "Windows 11", marker))
        // A stale mark is cleared even when the frame isn't asked for.
        assertFalse(customFrameThisStart(FrameOverride.Auto, "Windows 11", marker))
        assertFalse(marker.exists())
    }

    /** A handler that failed after the old procedure answered gets that answer back, not a second pass. */
    @Test
    fun aMessageIsPassedOnAtMostOnce() {
        var calls = 0
        val passed = PassOnce { ++calls; 42L }
        val answer = try {
            assertEquals(42L, passed.get())
            error("the handler failed after passing it on")
        } catch (_: IllegalStateException) {
            passed.get()
        }
        assertEquals(42L, answer)
        assertEquals(1, calls)
        // Not passed yet when the handler fails: the fall-back passes it, once.
        var late = 0
        val notYet = PassOnce { ++late; 7L }
        assertEquals(7L, notYet.get())
        assertEquals(7L, notYet.get())
        assertEquals(1, late)
    }

    @Test
    fun menuStatesAndSizesForUser32() {
        assertNull(restoreFlags(-1), "no such entry")
        assertEquals(Win.MF_BYCOMMAND or Win.MF_ENABLED, restoreFlags(0))
        assertEquals(Win.MF_BYCOMMAND or Win.MF_GRAYED, restoreFlags(Win.MF_GRAYED))
        assertEquals(Win.MF_BYCOMMAND or Win.MF_GRAYED or Win.MF_DISABLED, restoreFlags(Win.MF_GRAYED or Win.MF_DISABLED))
        // Other state bits (checked 0x8, default 0x1000) aren't EnableMenuItem's.
        assertEquals(Win.MF_BYCOMMAND or Win.MF_GRAYED, restoreFlags(Win.MF_GRAYED or 0x8 or 0x1000))
        assertEquals(0x04380780L, sizeLParam(1920, 1080))
        assertEquals(1920, lParamX(sizeLParam(1920, 1080)))
        assertEquals(1080, lParamY(sizeLParam(1920, 1080)))
    }
}
