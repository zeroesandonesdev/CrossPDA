package org.crosspda.hub.desktop

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.getBoundsInRoot
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.requestFocus
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.test.withKeyDown
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntRect
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import org.crosspda.hub.desktop.ui.components.DateField
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.EditWindow
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.LocalDialogWidth
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.TimeField
import org.crosspda.hub.desktop.ui.components.dateInWords
import org.crosspda.hub.desktop.ui.components.dropDownOffset
import org.crosspda.hub.desktop.ui.components.readDate
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import java.time.LocalDate
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The item dialogs' form parts (design D18, task 15.3), in both styles. */
@OptIn(ExperimentalTestApi::class)
class FormTest {
    private fun sized(w: Float, h: Float, block: ComposeUiTest.(Skin) -> Unit) {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = Size(w, h), density = Density(1f)) { block(skin) }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    private val repeats = listOf("None", "Every day", "Every week", "Every 2 weeks", "Every month", "Every year")

    @Test
    fun groupsAndRowsLayOutTheirLabels() = sized(900f, 600f) { skin ->
        var narrow by mutableStateOf(false)
        setContent {
            HubTheme(skin = skin) {
                CompositionLocalProvider(LocalDialogWidth provides (if (narrow) 500.dp else 640.dp)) {
                    Box(Modifier.width(592.dp)) {
                        FieldGroup("When", "when") {
                            FieldRow("Due", "due") { TextBox("2026-12-12", {}, "due-box") }
                        }
                    }
                }
            }
        }
        onNodeWithTag("when-title").assertTextEquals("When")
        val label = onNodeWithTag("due-label").getBoundsInRoot()
        val box = onNodeWithTag("due-box").getBoundsInRoot()
        assertEquals(112f, label.right.value - label.left.value, 0.5f)
        assertTrue(label.right < box.left && label.top < box.bottom)
        narrow = true
        waitForIdle()
        val label2 = onNodeWithTag("due-label").getBoundsInRoot()
        val box2 = onNodeWithTag("due-box").getBoundsInRoot()
        assertTrue(label2.bottom <= box2.top, "label above the field under 520 dp")
    }

    @Test
    fun chipsToggleActRemoveAndAdd() = bothStyles { skin ->
        var on by mutableStateOf(false)
        var acted = 0
        var removed = 0
        var added = 0
        setContent {
            HubTheme(skin = skin) {
                Column {
                    Chip("Thu", "thu", ChipKind.Toggle, selected = on, width = 40.dp) { on = !on }
                    Chip("Today", "today", onClick = { acted++ })
                    Chip("Home", "home", ChipKind.Input, bold = true, onRemove = { removed++ })
                    Chip("Tag", "add", ChipKind.Add) { added++ }
                    Chip("Fri", "fri", ChipKind.Toggle, selected = true, enabled = false) {}
                }
            }
        }
        onNodeWithTag("thu").assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Checkbox)).assertIsNotSelected().assertIsOff()
        assertEquals(40f, onNodeWithTag("thu").getBoundsInRoot().let { it.right.value - it.left.value }, 0.5f)
        onNodeWithTag("thu").performClick()
        waitForIdle()
        onNodeWithTag("thu").assertIsSelected().assertIsOn()
        onNodeWithTag("today").assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Button)).performClick()
        onNodeWithTag("home-remove").performClick()
        onNodeWithTag("add").assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.Button)).performClick()
        onNodeWithTag("fri").assertIsSelected().assertIsNotEnabled()
        assertEquals(1, acted)
        assertEquals(1, removed)
        assertEquals(1, added)
        val h = onNodeWithTag("today").getBoundsInRoot().let { it.bottom.value - it.top.value }
        assertTrue(h > 0f)
    }

    @Test
    fun aDropDownPicksByClickAndByKeys() = bothStyles { skin ->
        var picked by mutableStateOf(0)
        setContent { HubTheme(skin = skin) { DropDown(repeats, picked, "repeat", { picked = it }) } }
        onNodeWithTag("repeat").assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.DropdownList))
        onNodeWithTag("repeat").assertTextEquals("None", includeEditableText = false)
        // By click.
        onNodeWithTag("repeat").performClick()
        waitForIdle()
        onNodeWithTag("repeat-list").assertIsDisplayed().assertIsFocused()
        onNodeWithTag("repeat-item-0").assertIsSelected()
        onNodeWithTag("repeat-item-2").performClick()
        waitForIdle()
        assertEquals(2, picked)
        onNodeWithTag("repeat-list").assertDoesNotExist()
        onNodeWithTag("repeat").assertIsFocused()
        // By keys: Alt+Down opens, Down twice, Enter.
        onNodeWithTag("repeat").performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionDown) } }
        waitForIdle()
        onNodeWithTag("repeat-list").performKeyInput { pressKey(Key.DirectionDown); pressKey(Key.DirectionDown) }
        onNodeWithTag("repeat-list").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        assertEquals(4, picked)
        onNodeWithTag("repeat").assertTextEquals("Every month", includeEditableText = false)
        // Enter opens it; Escape closes it without a change.
        onNodeWithTag("repeat").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        onNodeWithTag("repeat-list").performKeyInput { pressKey(Key.DirectionUp); pressKey(Key.Escape) }
        waitForIdle()
        onNodeWithTag("repeat-list").assertDoesNotExist()
        assertEquals(4, picked)
    }

    @Test
    fun escapeInADropDownInsideADialogClosesOnlyTheList() = sized(1100f, 720f) { skin ->
        var cancelled = 0
        var picked by mutableStateOf(0)
        setContent {
            HubTheme(skin = skin) {
                EditWindow("Task", false, "win", onOk = {}, onCancel = { cancelled++ }) {
                    Box(Modifier.width(10.dp).height(1200.dp))
                    DropDown(repeats, picked, "repeat", { picked = it })
                }
            }
        }
        onNodeWithTag("repeat").requestFocus()
        onNodeWithTag("repeat").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        onNodeWithTag("repeat-list").assertIsDisplayed()
        // In the scrolled body, the list sits next to its button and inside the window.
        val button = onNodeWithTag("repeat").getBoundsInRoot()
        val list = onNodeWithTag("repeat-list").getBoundsInRoot()
        assertTrue(list.top.value >= button.bottom.value || list.bottom.value <= button.top.value, "list beside its button: $button $list")
        assertTrue(list.bottom.value <= 720.5f && list.top.value >= 0f)
        onNodeWithTag("repeat-list").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        onNodeWithTag("repeat-list").assertDoesNotExist()
        onNodeWithTag("win").assertIsDisplayed()
        assertEquals(0, cancelled)
        onNodeWithTag("repeat").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        assertEquals(1, cancelled)
    }

    @Test
    fun aDropDownNearTheBottomOpensAbove() = sized(600f, 400f) { skin ->
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.fillMaxSize()) {
                    Box(Modifier.align(Alignment.BottomEnd)) { DropDown(repeats, 0, "repeat", {}) }
                }
            }
        }
        onNodeWithTag("repeat").performClick()
        waitForIdle()
        val button = onNodeWithTag("repeat").getBoundsInRoot()
        val list = onNodeWithTag("repeat-list").getBoundsInRoot()
        assertTrue(list.bottom <= button.top, "above: $button $list")
        assertTrue(list.right.value <= 600.5f)
    }

    @Test
    fun thePopupGoesWhereItFits() {
        val window = IntSize(800, 600)
        val popup = IntSize(200, 150)
        assertEquals(IntOffset(100, 134), dropDownOffset(IntRect(100, 100, 300, 130), window, popup, 4))
        // Near the bottom: above.
        assertEquals(IntOffset(100, 396), dropDownOffset(IntRect(100, 550, 300, 580), window, popup, 4))
        // Near the right edge: moved left to fit.
        assertEquals(IntOffset(600, 134), dropDownOffset(IntRect(700, 100, 790, 130), window, popup, 4))
        // Fits neither way: as low as it fits.
        assertEquals(IntOffset(0, 0), dropDownOffset(IntRect(0, 50, 100, 80), IntSize(800, 120), popup, 4))
    }

    @Test
    fun aDatePickedInThePopupFillsTheBox() = bothStyles { skin ->
        var text by mutableStateOf("2026-12-12")
        setContent { HubTheme(skin = skin) { DateField(text, { text = it }, "due", today = LocalDate.of(2026, 12, 28)) } }
        onNodeWithTag("due-words").assertTextEquals("Saturday 12 December")
        onNodeWithTag("due-pick").performClick()
        waitForIdle()
        onNodeWithTag("due-popup").assertIsDisplayed().assertIsFocused()
        onNodeWithTag("due-month-2026-12-30").performClick()
        waitForIdle()
        assertEquals("2026-12-30", text)
        onNodeWithTag("due-popup").assertDoesNotExist()
        onNodeWithTag("due-words").assertTextEquals("Wednesday 30 December")
        // Alt+Down in the box opens it; the arrows change month; Escape closes it alone.
        onNodeWithTag("due").requestFocus()
        onNodeWithTag("due").performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionDown) } }
        waitForIdle()
        onNodeWithTag("due-month-next").performClick()
        waitForIdle()
        onNodeWithTag("due-month-2027-01-15").assertIsDisplayed()
        onNodeWithTag("due-popup").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        onNodeWithTag("due-popup").assertDoesNotExist()
        assertEquals("2026-12-30", text)
        // Unreadable: no words.
        onNodeWithTag("due").performTextReplacement("2026-13-40")
        waitForIdle()
        onNodeWithTag("due-words").assertDoesNotExist()
    }

    @Test
    fun problemTextShowsUnderTheField() = bothStyles { skin ->
        setContent {
            HubTheme(skin = skin) {
                Column {
                    DateField("2026-13-40", {}, "due", today = LocalDate.of(2026, 12, 28), problem = "Type the due date as YYYY-MM-DD")
                    TimeField("25:00", {}, "start", problem = "Type the start as HH:MM")
                }
            }
        }
        val box = onNodeWithTag("due").getBoundsInRoot()
        onNodeWithTag("due-problem").assertTextEquals("Type the due date as YYYY-MM-DD")
        assertTrue(onNodeWithTag("due-problem").getBoundsInRoot().top >= box.bottom)
        onNodeWithTag("due-words").assertDoesNotExist()
        onNodeWithTag("start-problem").assertTextEquals("Type the start as HH:MM")
        assertEquals(72f, onNodeWithTag("start").getBoundsInRoot().let { it.right.value - it.left.value }, 24f)
    }

    @Test
    fun aGreyedSwitchPicksNothing() = bothStyles { skin ->
        var picked = 1
        setContent { HubTheme(skin = skin) { Switch(listOf("1", "2", "3", "4", "5"), 1, "priority", enabled = false) { picked = it } } }
        onNodeWithTag("priority-3").assertIsNotEnabled().performClick()
        onNodeWithTag("priority-1").assertIsSelected()
        assertEquals(1, picked)
    }

    // 15.5 review: a one-stop switch with nothing chosen (a value outside its items) is safe: an arrow picks the nearest end.
    @Test
    fun aOneStopSwitchWithNothingChosen() = bothStyles { skin ->
        var picked = -1
        var shown by mutableStateOf(7)
        setContent {
            HubTheme(skin = skin) {
                Switch(listOf("1", "2", "3", "4", "5"), shown, "priority", firstTag = 1, oneStop = true, name = "Priority") { picked = it; shown = it }
            }
        }
        onNodeWithTag("priority").assertContentDescriptionEquals("Priority")
        for (n in 1..5) onNodeWithTag("priority-$n").assertIsNotSelected()
        onNodeWithTag("priority").requestFocus()
        onNodeWithTag("priority").performKeyInput { pressKey(Key.DirectionLeft) }
        waitForIdle()
        assertEquals(4, picked)
        onNodeWithTag("priority-5").assertIsSelected()
        shown = -1
        waitForIdle()
        onNodeWithTag("priority").performKeyInput { pressKey(Key.DirectionRight) }
        waitForIdle()
        assertEquals(0, picked)
        onNodeWithTag("priority-1").assertIsSelected()
    }

    @Test
    fun datesInWords() {
        assertEquals("Tuesday 30 December", dateInWords(LocalDate.of(2025, 12, 30)))
        assertEquals(LocalDate.of(2026, 2, 28), readDate(" 2026-02-28 "))
        assertNull(readDate("2026-02-30"))
        assertNull(readDate("26-02-03"))
        assertNull(readDate("tomorrow"))
    }

    @Test
    fun theNewPairsHaveEnoughContrast() {
        fun lum(c: Color): Double {
            fun ch(v: Float) = if (v <= 0.03928f) v / 12.92 else Math.pow((v + 0.055) / 1.055, 2.4)
            return 0.2126 * ch(c.red) + 0.7152 * ch(c.green) + 0.0722 * ch(c.blue)
        }
        fun over(top: Color, under: Color) = Color(
            top.red * top.alpha + under.red * (1 - top.alpha),
            top.green * top.alpha + under.green * (1 - top.alpha),
            top.blue * top.alpha + under.blue * (1 - top.alpha),
        )
        fun ratio(a: Color, b: Color): Double {
            val (x, y) = lum(a) to lum(b)
            return (maxOf(x, y) + 0.05) / (minOf(x, y) + 0.05)
        }
        val problems = mutableListOf<String>()
        for (skin in listOf(LightSkin, DarkSkin, NativeLightSkin, NativeDarkSkin)) {
            val c = skin.colors
            val group = if (skin.style == org.crosspda.hub.desktop.ui.skin.SkinStyle.Fluent) over(c.sidebar, c.background) else c.background
            val pairs = mapOf(
                "group heading" to ratio(c.text, group),
                "row label" to ratio(c.secondary, group),
                "chip text" to ratio(c.text, c.background),
                "add chip and words" to ratio(c.secondary, c.background),
                "toggle chip on" to ratio(c.onAccent, org.crosspda.hub.desktop.ui.components.accentFillFor(c)),
                "problem text" to ratio(org.crosspda.hub.desktop.ui.components.legibleText(c.today, c.background, c), c.background),
                "dropdown row picked by keys" to ratio(c.text, if (skin.style == org.crosspda.hub.desktop.ui.skin.SkinStyle.Fluent) over(c.text.copy(alpha = 0.05f), c.background) else c.selected),
                "greyed switch's chosen segment" to ratio(c.secondary, c.divider),
            )
            for ((what, r) in pairs) if (r < 4.5) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
            // Native keeps the skin's own accent and today colours (they already read).
            if (skin.style == org.crosspda.hub.desktop.ui.skin.SkinStyle.Fluent) {
                assertEquals(c.accent, org.crosspda.hub.desktop.ui.components.accentFillFor(c), skin.name)
                assertEquals(c.today, org.crosspda.hub.desktop.ui.components.legibleText(c.today, c.background, c), skin.name)
            }
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // Review of 15.3: a press outside a popup closes it and presses nothing else.
    @Test
    fun aPressOutsideAPopupOnlyClosesIt() = sized(1100f, 720f) { skin ->
        var saved = 0
        var picked by mutableStateOf(0)
        var date by mutableStateOf("2026-12-12")
        setContent {
            HubTheme(skin = skin) {
                EditWindow("Task", false, "win", onOk = { saved++ }, onCancel = {}) {
                    DropDown(repeats, picked, "repeat", { picked = it })
                    DateField(date, { date = it }, "due", today = LocalDate.of(2026, 12, 28))
                }
            }
        }
        onNodeWithTag("repeat").performClick()
        waitForIdle()
        onNodeWithTag("repeat-list").assertIsDisplayed()
        onNodeWithTag("win-ok").performClick()
        waitForIdle()
        onNodeWithTag("repeat-list").assertDoesNotExist()
        assertEquals(0, saved)
        // A press on its own button closes it and doesn't open it again.
        onNodeWithTag("repeat").performClick()
        waitForIdle()
        onNodeWithTag("repeat").performClick()
        waitForIdle()
        onNodeWithTag("repeat-list").assertDoesNotExist()
        // The date popup: the same.
        onNodeWithTag("due-pick").performClick()
        waitForIdle()
        onNodeWithTag("due-popup").assertIsDisplayed()
        onNodeWithTag("due-pick").performClick()
        waitForIdle()
        onNodeWithTag("due-popup").assertDoesNotExist()
        onNodeWithTag("due-pick").performClick()
        waitForIdle()
        onNodeWithTag("win-ok").performClick()
        waitForIdle()
        onNodeWithTag("due-popup").assertDoesNotExist()
        assertEquals(0, saved)
        assertEquals("2026-12-12", date)
        assertEquals(0, picked)
        // Then Save works.
        onNodeWithTag("win-ok").performClick()
        assertEquals(1, saved)
    }

    @Test
    fun aLongListScrollsToTheKeyboardsRow() = sized(900f, 700f) { skin ->
        val many = List(30) { "Notebook ${it + 1}" }
        setContent { HubTheme(skin = skin) { DropDown(many, 0, "nb", {}) } }
        onNodeWithTag("nb").performClick()
        waitForIdle()
        onNodeWithTag("nb-list").assert(SemanticsMatcher.keyIsDefined(SemanticsProperties.SelectableGroup).or(SemanticsMatcher("has a selectable group") { n -> n.children.any { SemanticsProperties.SelectableGroup in it.config } }))
        onNodeWithTag("nb-item-0").assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, Role.RadioButton)).assertIsSelected()
        onNodeWithTag("nb-list").performKeyInput { pressKey(Key.MoveEnd) }
        waitForIdle()
        onNodeWithTag("nb-item-29").assertIsDisplayed()
        val list = onNodeWithTag("nb-list").getBoundsInRoot()
        val last = onNodeWithTag("nb-item-29").getBoundsInRoot()
        assertTrue(last.bottom <= list.bottom && last.top >= list.top, "$last in $list")
    }

    @Test
    fun datesStayInWesternDigitsInAnyLocale() {
        val before = java.util.Locale.getDefault()
        try {
            java.util.Locale.setDefault(java.util.Locale.forLanguageTag("fa-IR"))
            // The locale really changes digits (else this test proves nothing).
            assertTrue("%d".format(5) != "5")
            assertEquals("2026-12-30", formatDate(20261230))
            assertEquals("07:05", formatTime(425))
            assertEquals("12-30", formatContactDate(1230))
            assertEquals(20261230, parseDate("2026-12-30"))
        } finally {
            java.util.Locale.setDefault(before)
        }
    }

    @Test
    fun aDatePickedInAnotherLocaleIsWestern() {
        val before = java.util.Locale.getDefault()
        try {
            java.util.Locale.setDefault(java.util.Locale.forLanguageTag("fa-IR"))
            runSkikoComposeUiTest(size = Size(800f, 600f), density = Density(1f)) {
                var text by mutableStateOf("2026-12-12")
                setContent { HubTheme(skin = LightSkin) { DateField(text, { text = it }, "due", today = LocalDate.of(2026, 12, 28)) } }
                onNodeWithTag("due-pick").performClick()
                waitForIdle()
                onNodeWithTag("due-month-2026-12-30").performClick()
                waitForIdle()
                assertEquals("2026-12-30", text)
            }
        } finally {
            java.util.Locale.setDefault(before)
        }
    }
}
