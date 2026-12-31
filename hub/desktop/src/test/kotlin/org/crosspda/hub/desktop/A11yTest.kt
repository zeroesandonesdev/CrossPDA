package org.crosspda.hub.desktop

import androidx.compose.ui.graphics.compositeOver
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.TEXT_CONTRAST
import org.crosspda.hub.desktop.ui.components.accentFillFor
import org.crosspda.hub.desktop.ui.components.contrastRatio
import org.crosspda.hub.desktop.ui.components.legibleFill
import org.crosspda.hub.desktop.ui.components.legibleText
import org.crosspda.hub.desktop.ui.components.messageFill
import org.crosspda.hub.desktop.ui.components.statusDotColor
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.SkinStyle
import kotlin.test.Test
import kotlin.test.assertTrue

/** The minimum contrast for marks that carry meaning (ticks, focus outlines, a chosen radio's dot): WCAG 1.4.11. */
private const val MARK_CONTRAST = 3.0

/** Redesign 15.11: the accessibility pass over the group 15 dialogs, panes and strip. */
class A11yTest {
    private val skins = listOf(LightSkin, DarkSkin, NativeLightSkin, NativeDarkSkin)

    // Every text and mark the new components draw, on the fill it is drawn on, in all four skins:
    // text at 4.5:1 (WCAG 1.4.3), marks that carry meaning at 3:1 (WCAG 1.4.11). Greyed controls are exempt.
    @Test
    fun theNewPartsReadInEverySkin() {
        val problems = mutableListOf<String>()
        for (skin in skins) {
            val c = skin.colors
            // A group, the details pane and the strip's panes: the sidebar fill (translucent in Native) over the background.
            val group = if (skin.style == SkinStyle.Fluent) c.sidebar.compositeOver(c.background) else c.background
            val pane = c.sidebar.compositeOver(c.background)
            val accent = accentFillFor(c)
            val text = mapOf(
                "accent button, on chip, chosen segment and day: label on the accent fill" to contrastRatio(c.onAccent, accent),
                "icon bar's chosen entry" to contrastRatio(c.onAccent, legibleFill(c.railSelected, c.onAccent, c)),
                "Agenda's today badge (16.4: the accent fill)" to contrastRatio(c.onAccent, accentFillFor(c)),
                "text on the background" to contrastRatio(c.text, c.background),
                "text in a group" to contrastRatio(c.text, group),
                "text in a pane" to contrastRatio(c.text, pane),
                "text on a selected row" to contrastRatio(c.text, c.selected),
                "labels, hints and the type line on the background" to contrastRatio(c.secondary, c.background),
                "labels in a group" to contrastRatio(c.secondary, group),
                "labels in a pane" to contrastRatio(c.secondary, pane),
                "links on the background" to contrastRatio(c.link, c.background),
                "links in a group" to contrastRatio(c.link, group),
                "links in a pane" to contrastRatio(c.link, pane),
                "problem text" to contrastRatio(legibleText(c.today, c.background, c), c.background),
                "problem text in a group" to contrastRatio(legibleText(c.today, c.background, c), group),
                "letters of the alphabet strip" to contrastRatio(legibleText(c.accent, c.background, c), c.background),
                "drop target row's title" to contrastRatio(legibleText(c.accent, c.selected, c), c.selected),
                "menu tick on a highlighted row" to contrastRatio(legibleText(c.accent, c.selected, c), c.selected),
                // 16.7 review: rowLegible's pairs, the row's fill when selected, else what the table lies on.
                "overdue date in the Calendar's side table" to contrastRatio(legibleText(c.today, pane, c), pane),
                "overdue date on a selected side row" to c.selected.compositeOver(pane).let { contrastRatio(legibleText(c.today, it, c), it) },
                "missed date in the Tasks table" to contrastRatio(legibleText(c.today, c.background, c), c.background),
                "missed date on a selected Tasks row" to c.selected.compositeOver(c.background).let { contrastRatio(legibleText(c.today, it, c), it) },
                "information bar" to contrastRatio(c.text, messageFill(MessageKind.Info, c)),
                "question bar" to contrastRatio(c.text, messageFill(MessageKind.Question, c)),
                "problem bar" to contrastRatio(c.text, messageFill(MessageKind.Problem, c)),
            )
            val marks = mapOf(
                "focus outline on the background" to contrastRatio(c.text, c.background),
                "focus outline in a pane" to contrastRatio(c.text, pane),
                "focused field's line and chosen tab's line" to contrastRatio(c.accent, c.background),
                "a ticked box or chosen radio against the background" to contrastRatio(accent, c.background),
                "a ticked box in a pane" to contrastRatio(accent, pane),
                "an empty box's outline" to contrastRatio(c.secondary, c.background),
                "tick on a ticked box" to contrastRatio(c.onAccent, accent),
                "read-only tick" to contrastRatio(c.background, c.secondary),
                // 16.9: a paired device's state dot in a Sync page section (the text beside it says the state).
                "device dot, waiting or live, on the background" to contrastRatio(c.accent, c.background),
                "device dot, waiting or live, in a section card" to contrastRatio(c.accent, pane),
                "device dot, not connected, on the background" to contrastRatio(c.faint, c.background),
                "device dot, not connected, in a section card" to contrastRatio(c.faint, pane),
            )
            for ((what, r) in text) if (r < TEXT_CONTRAST) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
            for ((what, r) in marks) if (r < MARK_CONTRAST) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1 (a mark)"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // Redesign 16.1: the frame's new parts. Sync now's label and detail on the accent fill, the status bar's text
    // and its dot on the bar, and the icon bar's labels and chosen mark, in all four skins.
    @Test
    fun theFramePartsReadInEverySkin() {
        val problems = mutableListOf<String>()
        for (skin in skins) {
            val c = skin.colors
            val bar = c.header.compositeOver(c.background)
            val rail = c.rail.compositeOver(c.background)
            val text = mapOf(
                "Sync now and who waits, on the accent fill" to contrastRatio(c.onAccent, accentFillFor(c)),
                "toolbar labels" to contrastRatio(c.text, c.background),
                "status bar text" to contrastRatio(c.secondary, bar),
                "icon bar labels" to contrastRatio(c.railText, rail),
            )
            val marks = mapOf(
                "status bar dot" to contrastRatio(statusDotColor(c), bar),
                "icon bar icons" to contrastRatio(c.railText, rail),
                "icon bar badge" to contrastRatio(c.badge, rail),
            )
            for ((what, r) in text) if (r < TEXT_CONTRAST) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
            for ((what, r) in marks) if (r < MARK_CONTRAST) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1 (a mark)"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // Redesign 16.2 and 16.3: a plain Classic button's and a closed dropdown's border (the secondary colour) stands
    // out at 3:1 on the background and in a pane, so the control's edge is seen (WCAG 1.4.11), in Light and Dark.
    @Test
    fun aClassicButtonsBorderStandsOut() {
        val problems = mutableListOf<String>()
        for (skin in skins.filter { it.style == SkinStyle.Classic }) {
            val c = skin.colors
            val marks = mapOf(
                "a plain button's border on the background" to contrastRatio(c.secondary, c.background),
                "a plain button's border in a pane" to contrastRatio(c.secondary, c.sidebar.compositeOver(c.background)),
                "a plain button's border on a selected row" to contrastRatio(c.secondary, c.selected),
                // 16.3: a closed dropdown's border is the same colour, on the background and in a pane.
                "a dropdown's border on the background" to contrastRatio(c.secondary, c.background),
                "a dropdown's border in a pane" to contrastRatio(c.secondary, c.sidebar.compositeOver(c.background)),
            )
            for ((what, r) in marks) if (r < MARK_CONTRAST) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1 (a mark)"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // The known Classic problem: white on the raw accent is 4.11:1 in Light and 2.94:1 in Dark; the fill is darkened, Native's is kept.
    @Test
    fun theClassicAccentFillIsDarkenedAndNativesKept() {
        for (skin in skins) {
            val c = skin.colors
            assertTrue(contrastRatio(c.onAccent, accentFillFor(c)) >= TEXT_CONTRAST, skin.name)
            if (contrastRatio(c.onAccent, c.accent) >= TEXT_CONTRAST) assertTrue(accentFillFor(c) == c.accent, "${skin.name} kept")
        }
        assertTrue(contrastRatio(LightSkin.colors.onAccent, LightSkin.colors.accent) < TEXT_CONTRAST)
        assertTrue(contrastRatio(DarkSkin.colors.onAccent, DarkSkin.colors.accent) < TEXT_CONTRAST)
        assertTrue(accentFillFor(NativeLightSkin.colors) == NativeLightSkin.colors.accent)
        assertTrue(accentFillFor(NativeDarkSkin.colors) == NativeDarkSkin.colors.accent)
    }

    // pim-projects 6.7: the Projects screen, the target markers and the attachment chips, in all four skins.
    @Test
    fun theProjectPartsReadInEverySkin() {
        val problems = mutableListOf<String>()
        for (skin in skins) {
            val c = skin.colors
            val selected = c.selected.compositeOver(c.background)
            val text = mapOf(
                "a project page's section heading and row title" to contrastRatio(c.text, c.background),
                "a project row's detail and the page's dates" to contrastRatio(c.secondary, c.background),
                "a project task row's Missed date" to contrastRatio(legibleText(c.today, c.background, c), c.background),
                "the Projects table's Target column on a selected row" to contrastRatio(c.text, selected),
                "an attachment chip's name, size and \"not on this computer\"" to contrastRatio(c.text, c.background),
            )
            // The narrow target flag on each fill it can sit on: the page, a picked entry, a picked Month day.
            val pickedDay = c.accentSoft.compositeOver(c.background)
            val marks = mapOf(
                "a narrow target marker's flag" to contrastRatio(legibleText(c.accent, c.background, c), c.background),
                "a narrow target marker's flag, picked" to contrastRatio(legibleText(c.accent, selected, c), selected),
                "a narrow target marker's flag in a picked Month day" to contrastRatio(legibleText(c.accent, pickedDay, c), pickedDay),
                "a project row's type icon" to contrastRatio(c.secondary, c.background),
            )
            for ((what, r) in text) if (r < TEXT_CONTRAST) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
            for ((what, r) in marks) if (r < MARK_CONTRAST) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1 (a mark)"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }
}
