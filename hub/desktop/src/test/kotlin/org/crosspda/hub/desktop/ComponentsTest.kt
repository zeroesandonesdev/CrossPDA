package org.crosspda.hub.desktop

import androidx.compose.foundation.layout.fillMaxWidth
import kotlin.test.assertFalse
import androidx.compose.ui.test.onRoot
import org.crosspda.hub.desktop.ui.skin.SkinStyle
import org.crosspda.hub.desktop.ui.layouts.fitPanes
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.unit.Density
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.test.requestFocus
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.platform.testTag
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.ui.test.click
import androidx.compose.ui.test.performMultiModalInput
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onLast
import androidx.compose.ui.test.withKeyDown
import org.crosspda.hub.desktop.ui.components.CheckBox
import org.crosspda.hub.desktop.ui.components.ActionButton
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.accentFillFor
import androidx.compose.foundation.layout.width
import androidx.compose.ui.semantics.Role as UiRole
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.getBoundsInRoot
import org.crosspda.hub.desktop.ui.components.ToolButton
import org.crosspda.hub.desktop.ui.components.TextInput
import org.crosspda.hub.desktop.ui.components.TickBox
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.ScrollPane
import org.crosspda.hub.desktop.ui.components.SkinMenus
import androidx.compose.foundation.ScrollState
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.test.performTextInput
import org.crosspda.hub.desktop.ui.components.prunedSelection
import org.crosspda.hub.desktop.ui.components.typedChar
import org.crosspda.hub.desktop.ui.components.nextJump
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.rightClick
import androidx.compose.ui.test.v2.runComposeUiTest
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.AlphabetStrip
import org.crosspda.hub.desktop.ui.components.Cell
import org.crosspda.hub.desktop.ui.components.DetailLine
import org.crosspda.hub.desktop.ui.components.DetailsPane
import org.crosspda.hub.desktop.ui.components.EditWindow
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MenuItem
import org.crosspda.hub.desktop.ui.components.NowLine
import org.crosspda.hub.desktop.ui.components.SmallMonth
import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.components.Tabs
import org.crosspda.hub.desktop.ui.components.TimelineRow
import org.crosspda.hub.desktop.ui.components.TypeAhead
import org.crosspda.hub.desktop.ui.components.groupLabel
import org.crosspda.hub.desktop.ui.components.jumpIndex
import org.crosspda.hub.desktop.ui.components.monthGrid
import org.crosspda.hub.desktop.ui.components.nextSort
import org.crosspda.hub.desktop.ui.components.selectionAfterClick
import org.crosspda.hub.desktop.ui.components.stripGroups
import org.crosspda.hub.desktop.ui.components.stripIndex
import org.crosspda.hub.desktop.ui.components.stripLetter
import org.crosspda.hub.desktop.ui.layouts.Columns
import org.crosspda.hub.desktop.ui.layouts.Slot
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import androidx.compose.ui.test.ComposeUiTest
import org.crosspda.hub.desktop.ui.skin.IconId
import java.time.DayOfWeek
import java.time.LocalDate
import java.time.YearMonth
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

// Shared components (hub-desktop-redesign 1.4).

private data class Person(val id: Int, val name: String, val phone: String)

private val PEOPLE = listOf(
    Person(1, "Adams, Jo", "0161 222"), Person(2, "Brown, Lee", "07700 111"), Person(3, "Émile, Zoë", "0113 4"),
    Person(4, "Shah, Priya", "07700 900"), Person(5, "Taylor, Sam", "0113 496"), Person(6, "3M Helpdesk", "0800"),
)

@OptIn(ExperimentalTestApi::class)
class ComponentsTest {
    @Test
    fun clicksSelectAloneToggleWithCtrlAndRangeWithShift() {
        val order = listOf(1, 2, 3, 4, 5)
        assertEquals(setOf(3) to 3, selectionAfterClick(order, setOf(1, 2), 1, 3, ctrl = false, shift = false))
        assertEquals(setOf(1, 2, 3) to 3, selectionAfterClick(order, setOf(1, 2), 1, 3, ctrl = true, shift = false))
        assertEquals(setOf(1) to 2, selectionAfterClick(order, setOf(1, 2), 1, 2, ctrl = true, shift = false))
        assertEquals(setOf(2, 3, 4) to 2, selectionAfterClick(order, setOf(2), 2, 4, ctrl = false, shift = true))
        assertEquals(setOf(2, 3, 4) to 4, selectionAfterClick(order, setOf(4), 4, 2, ctrl = false, shift = true))
        assertEquals(setOf(5, 1, 2) to 1, selectionAfterClick(order, setOf(5), 1, 2, ctrl = true, shift = true))
        // Shift with no anchor is a plain click.
        assertEquals(setOf(4) to 4, selectionAfterClick(order, emptySet(), null, 4, ctrl = false, shift = true))
    }

    @Test
    fun headerClicksSortAndFlip() {
        assertEquals(SortState(1, true), nextSort(null, 1))
        assertEquals(SortState(1, false), nextSort(SortState(1, true), 1))
        assertEquals(SortState(1, true), nextSort(SortState(1, false), 1))
        assertEquals(SortState(2, true), nextSort(SortState(1, false), 2))
    }

    @Test
    fun typingJumpsIgnoringCaseAndAccents() {
        val names = PEOPLE.map { it.name }
        assertEquals(3, jumpIndex(names, "sh"))
        assertEquals(2, jumpIndex(names, "emi"))
        assertEquals(-1, jumpIndex(names, "zz"))
        assertEquals(-1, jumpIndex(names, ""))
        val t = TypeAhead(1000)
        assertEquals("s", t.type('s', 0))
        assertEquals("sh", t.type('h', 500))
        assertEquals("t", t.type('t', 2000))
    }

    @Test
    fun theStripLettersAndGroups() {
        assertEquals('A', stripLetter("adams"))
        assertEquals('E', stripLetter("Émile"))
        assertEquals('#', stripLetter("3M Helpdesk"))
        assertEquals('#', stripLetter(""))
        assertEquals(27, stripGroups(40).size)
        assertEquals(listOf("ABC", "DEF", "GHI", "JKL", "MNO", "PQR", "STU", "VWX", "YZ#"), stripGroups(9))
        assertEquals(2, stripGroups(1).size)
        assertTrue(stripGroups(5).all { it.length == 6 || it == stripGroups(5).last() })
        assertEquals("ABC", groupLabel("ABC"))
        assertEquals("A-F", groupLabel("ABCDEF"))
        val names = PEOPLE.map { it.name }
        assertEquals(3, stripIndex(names, "S"))
        assertEquals(3, stripIndex(names, "STU"))
        assertEquals(5, stripIndex(names, "#"))
        assertEquals(-1, stripIndex(names, "Q"))
    }

    @Test
    fun monthsStartOnMonday() {
        val g = monthGrid(YearMonth.of(2026, 12))
        assertEquals(42, g.size)
        assertEquals(LocalDate.of(2026, 11, 30), g.first())
        assertTrue(g.chunked(7).all { it.first().dayOfWeek == DayOfWeek.MONDAY })
        assertEquals(LocalDate.of(2026, 12, 1), g[1])
    }

    @Test
    fun theTableSelectsOpensSortsAndShowsItsMenu() = bothStyles { skin ->
        var selection by mutableStateOf(emptySet<Int>())
        var sort by mutableStateOf<SortState?>(SortState(0))
        var opened: Person? = null
        var menuAction: String? = null
        setContent {
            HubTheme(skin = skin) {
                val rows = when (sort) {
                    SortState(0, false) -> PEOPLE.sortedByDescending { it.name }
                    SortState(1, true) -> PEOPLE.sortedBy { it.phone }
                    else -> PEOPLE.sortedBy { it.name }
                }
                Box(Modifier.size(600.dp, 400.dp)) {
                    Table(
                        rows, key = { it.id },
                        columns = listOf(TableColumn("Name", 2f) { Cell(it.name) }, TableColumn("Primary") { Cell(it.phone) }),
                        selection = selection, onSelectionChange = { selection = it }, tag = "t",
                        sort = sort, onSort = { sort = it }, onOpen = { opened = it },
                        menu = { p -> listOf(MenuItem("Edit") { menuAction = "edit ${p.id}" }, MenuItem("Delete", enabled = false) {}) },
                        jumpText = { it.name },
                    )
                }
            }
        }
        onNodeWithTag("t-row-2").performClick()
        assertEquals(setOf(2), selection)
        assertNull(opened)
        onNodeWithTag("t-row-4").performMouseInput { doubleClick() }
        assertEquals(setOf(4), selection)
        assertEquals(4, opened?.id)

        onNodeWithTag("t-sorted-0", useUnmergedTree = true).assertIsDisplayed()
        onNodeWithTag("t-head-0").performClick()
        assertEquals(SortState(0, false), sort)
        onNodeWithTag("t-head-1").performClick()
        assertEquals(SortState(1, true), sort)
        onNodeWithTag("t-sorted-1", useUnmergedTree = true).assertIsDisplayed()

        onNodeWithTag("t-row-5").performMouseInput { rightClick() }
        assertEquals(setOf(5), selection)
        onNodeWithTag("t-menu-Delete").assertIsDisplayed()
        onNodeWithTag("t-menu-Edit").performClick()
        assertEquals("edit 5", menuAction)
    }

    @Test
    fun theTableJumpsAndMovesWithTheKeyboard() = bothStyles { skin ->
        var selection by mutableStateOf(emptySet<Int>())
        var opened: Person? = null
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.size(600.dp, 400.dp)) {
                    Table(
                        PEOPLE, key = { it.id }, columns = listOf(TableColumn("Name") { Cell(it.name) }),
                        selection = selection, onSelectionChange = { selection = it }, tag = "t",
                        onOpen = { opened = it }, jumpText = { it.name },
                    )
                }
            }
        }
        onNodeWithTag("t-row-1").performClick()
        onNodeWithTag("t").performKeyInput { pressKey(Key.S); pressKey(Key.H) }
        assertEquals(setOf(4), selection)
        onNodeWithTag("t").performKeyInput { pressKey(Key.DirectionDown) }
        assertEquals(setOf(5), selection)
        onNodeWithTag("t").performKeyInput { pressKey(Key.Enter) }
        assertEquals(5, opened?.id)
    }

    @Test
    fun rowsFilteredOutOrDeletedDontStaySelected() = bothStyles { skin ->
        var rows by mutableStateOf(PEOPLE)
        var selection by mutableStateOf(emptySet<Int>())
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.size(600.dp, 400.dp)) {
                    Table(rows, key = { it.id }, columns = listOf(TableColumn("Name") { Cell(it.name) }), selection = selection, onSelectionChange = { selection = it }, tag = "t")
                }
            }
        }
        onNodeWithTag("t-row-2").performClick()
        onNodeWithTag("t-row-4").performMultiModalInput { key { keyDown(Key.CtrlLeft) }; mouse { click() }; key { keyUp(Key.CtrlLeft) } }
        assertEquals(setOf(2, 4), selection)
        rows = PEOPLE.filter { it.id != 4 } // filtered out
        waitForIdle()
        assertEquals(setOf(2), selection)
        rows = PEOPLE.filter { it.id != 4 && it.id != 2 } // deleted, the anchor with it
        waitForIdle()
        assertEquals(emptySet(), selection)
        // With the anchor gone, Shift+click selects just the row.
        onNodeWithTag("t-row-5").performMultiModalInput { key { keyDown(Key.ShiftLeft) }; mouse { click() }; key { keyUp(Key.ShiftLeft) } }
        assertEquals(setOf(5), selection)
        assertEquals(setOf(1, 3), prunedSelection(setOf(1, 3, 9), listOf(1, 2, 3)))
    }

    @Test
    fun tickingTwiceQuicklyDoesntOpen() = bothStyles { skin ->
        var opened = 0
        var checked by mutableStateOf(false)
        var selection by mutableStateOf(emptySet<Int>())
        setContent {
            HubTheme(skin = skin) {
                Column {
                    TimelineRow("", "Buy batteries", "Errands", tag = "task", checked = checked, onCheck = { checked = it }, onOpen = { opened++ })
                    Box(Modifier.size(600.dp, 300.dp)) {
                        Table(
                            PEOPLE, key = { it.id }, selection = selection, onSelectionChange = { selection = it }, tag = "t", onOpen = { opened++ },
                            columns = listOf(TableColumn("Done", widthDp = 30f) { p -> CheckBox(false, "tick-${p.id}") {} }, TableColumn("Name") { Cell(it.name) }),
                        )
                    }
                }
            }
        }
        onNodeWithTag("task-check").performMouseInput { doubleClick() }
        assertEquals(0, opened)
        assertEquals(false, checked) // ticked and unticked
        onNodeWithTag("tick-3").performMouseInput { doubleClick() }
        assertEquals(0, opened)
        // A Ctrl or Shift double click selects but doesn't open.
        onNodeWithTag("t-row-2").performMultiModalInput { key { keyDown(Key.CtrlLeft) }; mouse { doubleClick() }; key { keyUp(Key.CtrlLeft) } }
        onNodeWithTag("t-row-4").performMultiModalInput { key { keyDown(Key.ShiftLeft) }; mouse { doubleClick() }; key { keyUp(Key.ShiftLeft) } }
        assertEquals(0, opened)
        onNodeWithTag("t-row-4").performMouseInput { doubleClick() }
        assertEquals(1, opened)
    }

    @Test
    fun theTableMovesByPageAndEndsAndExtendsWithShift() = bothStyles { skin ->
        val many = (1..40).map { Person(it, "Person %02d".format(it), "") }
        var selection by mutableStateOf(emptySet<Int>())
        lateinit var list: LazyListState
        setContent {
            HubTheme(skin = skin) {
                list = rememberLazyListState()
                Box(Modifier.size(400.dp, 200.dp)) {
                    Table(many, key = { it.id }, columns = listOf(TableColumn("Name") { Cell(it.name) }), selection = selection, onSelectionChange = { selection = it }, tag = "t", state = list, jumpText = { it.name })
                }
            }
        }
        onNodeWithTag("t-row-2").performClick()
        onNodeWithTag("t").performKeyInput { pressKey(Key.DirectionDown) }
        assertEquals(setOf(3), selection)
        assertEquals(0, list.firstVisibleItemIndex) // already in view: no scroll
        onNodeWithTag("t").performKeyInput { withKeyDown(Key.ShiftLeft) { pressKey(Key.DirectionDown); pressKey(Key.DirectionDown) } }
        assertEquals(setOf(3, 4, 5), selection)
        onNodeWithTag("t").performKeyInput { pressKey(Key.MoveEnd) }
        assertEquals(setOf(40), selection)
        assertTrue(list.layoutInfo.visibleItemsInfo.any { it.index == 39 })
        onNodeWithTag("t").performKeyInput { pressKey(Key.PageUp) }
        val afterPage = selection.single()
        assertTrue(afterPage in 30..38, "$afterPage")
        assertTrue(list.layoutInfo.visibleItemsInfo.any { it.index == afterPage - 1 })
        onNodeWithTag("t").performKeyInput { pressKey(Key.MoveHome) }
        assertEquals(setOf(1), selection)
        assertEquals(0, list.firstVisibleItemIndex)
        onNodeWithTag("t").performKeyInput { pressKey(Key.PageDown) }
        assertTrue(selection.single() > 2)
        // Alt+letter is a menu key, not a jump.
        onNodeWithTag("t").performKeyInput { pressKey(Key.MoveHome); withKeyDown(Key.AltLeft) { pressKey(Key.P) } }
        assertEquals(setOf(1), selection)
    }

    @Test
    fun typingUsesTheTypedCharacter() {
        assertEquals('é', typedChar('é'.code, Key.Unknown))
        assertEquals('ж', typedChar('ж'.code, Key.Unknown))
        assertEquals('s', typedChar(0, Key.S)) // no character given: the key's
        assertNull(typedChar('\t'.code, Key.Tab))
        assertNull(typedChar(0xFFFF, Key.Unknown))
        assertEquals(2, jumpIndex(PEOPLE.map { it.name }, "ém"))
        // The same letter again moves on to the next row starting with it, round to the top.
        val names = listOf("Sam", "Bea", "Sue", "Sol")
        assertEquals(0, nextJump(names, "s", -1))
        assertEquals(2, nextJump(names, "ss", 0))
        assertEquals(3, nextJump(names, "sss", 2))
        assertEquals(0, nextJump(names, "ssss", 3))
        assertEquals(-1, nextJump(names, "zz", 0))
        assertEquals(2, nextJump(names, "su", 0))
    }

    @Test
    fun aTimelineRowSelectsOpensAndTicks() = bothStyles { skin ->
        var selected = 0
        var opened = 0
        var checked by mutableStateOf(false)
        setContent {
            HubTheme(skin = skin) {
                Column {
                    NowLine("10:41")
                    TimelineRow("09:00", "Walk with Sam", "Riverside", tag = "ev", icon = IconId.Event, onSelect = { selected++ }, onOpen = { opened++ })
                    TimelineRow("", "Buy batteries", "Errands", tag = "task", checked = checked, onCheck = { checked = it })
                }
            }
        }
        onNodeWithTag("now-line").assertIsDisplayed()
        onNodeWithTag("ev").performClick()
        assertEquals(1, selected)
        assertEquals(0, opened)
        onNodeWithTag("ev").performMouseInput { doubleClick() }
        assertEquals(1, opened)
        onNodeWithTag("task-check").performClick()
        assertTrue(checked)
    }

    @Test
    fun aSmallMonthPicksDaysAndMoves() = bothStyles { skin ->
        var month by mutableStateOf(YearMonth.of(2026, 12))
        var picked: LocalDate? = null
        setContent {
            HubTheme(skin = skin) {
                SmallMonth(month, today = LocalDate.of(2026, 12, 26), selected = picked, marked = setOf(LocalDate.of(2026, 12, 3)), tag = "m", onPick = { picked = it }, onMonth = { month = month.plusMonths(it.toLong()) })
            }
        }
        onNodeWithTag("m-2026-12-19").performClick()
        assertEquals(LocalDate.of(2026, 12, 19), picked)
        onNodeWithTag("m-next").performClick()
        assertEquals(YearMonth.of(2027, 1), month)
        onNodeWithTag("m-2027-01-31").assertIsDisplayed()
    }

    @Test
    fun tabsAndSwitchesSelect() = bothStyles { skin ->
        var tab by mutableStateOf(0)
        var mode by mutableStateOf(1)
        setContent {
            HubTheme(skin = skin) {
                Column {
                    Tabs(listOf("Day", "Week", "Month", "Year"), tab, "tabs") { tab = it }
                    Switch(listOf("View", "Edit"), mode, "mode") { mode = it }
                }
            }
        }
        onNodeWithTag("tabs-3").performClick()
        assertEquals(3, tab)
        onNodeWithTag("tabs-3").assertIsSelected()
        onNodeWithTag("mode-0").performClick()
        assertEquals(0, mode)
        onNodeWithTag("mode-0").assertIsSelected()
    }

    @Test
    fun theStripJumpsAndGreysEmptyLetters() = bothStyles { skin ->
        var picked: String? = null
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.height(600.dp)) { AlphabetStrip(PEOPLE.map { stripLetter(it.name) }.toSet(), "abc") { picked = it } }
            }
        }
        onNodeWithTag("abc-S").performClick()
        assertEquals("S", picked)
        onNodeWithTag("abc-Q").assertIsNotEnabled()
        onNodeWithTag("abc-#").performClick()
        assertEquals("#", picked)
    }

    @Test
    fun aShortStripShowsGroups() = bothStyles { skin ->
        var picked: String? = null
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.height(150.dp)) { AlphabetStrip(setOf('S'), "abc") { picked = it } }
            }
        }
        // 150 dp holds 9 entries of 16 dp: groups of three.
        onNodeWithTag("abc-STU").performClick()
        assertEquals("STU", picked)
        onNodeWithTag("abc-ABC").assertIsNotEnabled()
    }

    @Test
    fun theDetailsPaneHides() = bothStyles { skin ->
        var shown by mutableStateOf(true)
        setContent {
            HubTheme(skin = skin) {
                if (shown) DetailsPane("Priya Shah", "details", onHide = { shown = false }) { DetailLine("Mobile", "07700 900412") }
            }
        }
        onNodeWithTag("details-title").assertIsDisplayed()
        onNodeWithTag("details-hide").performClick()
        assertTrue(!shown)
    }

    @Test
    fun anEditWindowAsksBeforeDroppingChanges() = bothStyles { skin ->
        var open by mutableStateOf(true)
        var dirty by mutableStateOf(false)
        var saved = 0
        var cancelled = 0
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.size(800.dp, 600.dp)) {
                    if (open) EditWindow("Edit contact", dirty, "win", onOk = { saved++; open = false }, onCancel = { cancelled++; open = false }) {
                        Label("fields")
                    }
                }
            }
        }
        // Unchanged: the close mark just closes.
        onNodeWithTag("win-close").performClick()
        assertEquals(1, cancelled)
        open = true
        dirty = true
        waitForIdle()
        onNodeWithTag("win-close").performClick()
        onNodeWithTag("win-ask").assertIsDisplayed()
        onNodeWithTag("win-ask-keep").performClick()
        onNodeWithTag("win-title").assertIsDisplayed()
        assertEquals(1, cancelled)
        onNodeWithTag("modal-focus").performKeyInput { pressKey(Key.Escape) }
        onNodeWithTag("win-ask").assertIsDisplayed()
        // Escape in the question keeps editing.
        onAllNodesWithTag("modal-focus").onLast().performKeyInput { pressKey(Key.Escape) }
        onNodeWithTag("win-ask").assertDoesNotExist()
        onNodeWithTag("win-title").assertIsDisplayed()
        assertEquals(1, cancelled)
        assertEquals(0, saved)
        onNodeWithTag("modal-focus").performKeyInput { pressKey(Key.Escape) }
        onNodeWithTag("win-ask-save").performClick()
        assertEquals(1, saved)
        open = true
        waitForIdle()
        onNodeWithTag("win-close").performClick()
        onNodeWithTag("win-ask-discard").performClick()
        assertEquals(2, cancelled)
        open = true
        waitForIdle()
        onNodeWithTag("win-ok").performClick()
        assertEquals(2, saved)
        open = true
        waitForIdle()
        onNodeWithTag("win-cancel").performClick()
        assertEquals(3, cancelled)
    }

    @Test
    fun columnsLayOutTheirSlots() = bothStyles { skin ->
        var paneShown by mutableStateOf(true)
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.size(800.dp, 300.dp)) {
                    Columns(listOf(Slot.Fill("table"), Slot.Fixed("pane", 260f)), visible = { it != "pane" || paneShown }) { id ->
                        Label(id, tag = "slot-$id")
                    }
                }
            }
        }
        onNodeWithTag("slot-table").assertIsDisplayed()
        onNodeWithTag("slot-pane").assertIsDisplayed()
        paneShown = false
        waitForIdle()
        onNodeWithTag("slot-pane").assertDoesNotExistCompat()
    }

    // Task 14.2: the moved controls work the same in both styles.
    @Test
    fun theControlsClickTypeAndTick() = bothStyles { skin ->
        var clicks = 0
        var tools = 0
        var typed by mutableStateOf("")
        var submitted = 0
        var ticked by mutableStateOf(false)
        var boxed by mutableStateOf("")
        setContent {
            HubTheme(skin = skin) {
                Column {
                    ActionButton("Go", "go") { clicks++ }
                    ActionButton("Off", "off", enabled = false) { clicks += 100 }
                    ToolButton("Bold", "bold", enabled = true) { tools++ }
                    TextInput(typed, { typed = it }, "input", onSubmit = { submitted++ })
                    TickBox(ticked, "Tick", "tick") { ticked = !ticked }
                    TextBox(boxed, { boxed = it }, "box", placeholder = "Box")
                }
            }
        }
        onNodeWithTag("go").performClick()
        onNodeWithTag("off").performClick()
        assertEquals(1, clicks)
        onNodeWithTag("bold").performClick()
        assertEquals(1, tools)
        onNodeWithTag("input").performTextInput("abc")
        onNodeWithTag("input").performKeyInput { pressKey(Key.Enter) }
        assertEquals("abc", typed)
        assertEquals(1, submitted)
        onNodeWithTag("tick").performClick()
        assertTrue(ticked)
        onNodeWithTag("box").performTextInput("xy")
        assertEquals("xy", boxed)
    }

    // 16.2: one button look. ActionButton and the text ToolButton have ActionLink's size and colours (the same
    // pixels) plain, greyed and (ActionButton) selected; the primary ActionButton is the accent button; each is a
    // button named by its label, greyed ones say so; a label too long for its room is cut with an ellipsis but read
    // whole. In Classic a plain button's border is the secondary colour.
    @Test
    fun theButtonsDrawAsActionLinkDoes() = bothStyles { skin ->
        val long = "Restore from a backup made on another computer"
        setContent {
            HubTheme(skin = skin) {
                Column {
                    ActionLink("Back up\u2026", "link", {})
                    ActionButton("Back up\u2026", "button") {}
                    ToolButton("Back up\u2026", "tool", enabled = true) {}
                    ActionLink("Restore", "link-primary", {}, primary = true)
                    ActionButton("Restore", "button-primary", primary = true) {}
                    ActionLink("Off", "link-off", {}, enabled = false)
                    ActionButton("Off", "button-off", enabled = false) {}
                    ToolButton("Off", "tool-off", enabled = false) {}
                    ActionLink("Shown", "link-selected", {}, selected = true)
                    ActionButton("Shown", "button-selected", selected = true) {}
                    Box(Modifier.width(120.dp)) { ActionButton(long, "button-long") {} }
                    Box(Modifier.width(120.dp)) { ToolButton(long, "tool-long", enabled = true) {} }
                }
            }
        }
        waitForIdle()
        fun pixels(tag: String) = onNodeWithTag(tag).captureToImage().toPixelMap().let { m ->
            Triple(m.width, m.height, (0 until m.height).flatMap { y -> (0 until m.width).map { x -> m[x, y] } })
        }
        val link = pixels("link")
        assertEquals(link, pixels("button"), "ActionButton draws as ActionLink")
        assertEquals(link, pixels("tool"), "the text ToolButton draws as ActionLink")
        val primary = pixels("link-primary")
        assertEquals(primary, pixels("button-primary"), "the primary ActionButton draws as the primary ActionLink")
        val off = pixels("link-off")
        assertEquals(off, pixels("button-off"), "greyed alike")
        assertEquals(off, pixels("tool-off"), "the greyed text ToolButton too")
        val selected = pixels("link-selected")
        assertEquals(selected, pixels("button-selected"), "selected alike")
        val c = skin.colors
        assertTrue(selected.third.count { it == c.selected } > selected.third.size / 2, "the selected button is on the selected fill")
        assertTrue(link.third.none { it == c.selected }, "the plain button is not")
        val accent = accentFillFor(c)
        assertTrue(primary.third.count { it == accent } > primary.third.size / 2, "the primary button is on the accent fill")
        assertTrue(link.third.none { it == accent }, "the plain button is not")
        if (skin.style == org.crosspda.hub.desktop.ui.skin.SkinStyle.Classic) {
            // The border: the top row of pixels, on the plain button.
            val top = link.third.take(link.first)
            assertTrue(top.count { it == c.secondary } > top.size / 2, "the plain border is the secondary colour")
        }
        // Sizes from the skin's metrics: wider than the large padding on both sides.
        val bounds = onNodeWithTag("link").getBoundsInRoot()
        assertTrue(bounds.right - bounds.left > skin.metrics.lDp * 2, "padded across")
        val isButton = SemanticsMatcher.expectValue(SemanticsProperties.Role, UiRole.Button)
        for (tag in listOf("link", "button", "tool", "button-primary", "tool-off", "button-long", "tool-long")) onNodeWithTag(tag).assert(isButton)
        onNodeWithTag("button").assertTextEquals("Back up\u2026")
        onNodeWithTag("tool").assertTextEquals("Back up\u2026")
        for (tag in listOf("link-off", "button-off", "tool-off")) onNodeWithTag(tag).assertIsNotEnabled()
        onNodeWithTag("tool").assertIsEnabled()
        // One line, cut short where there is no room, the whole label still read.
        for (tag in listOf("button-long", "tool-long")) {
            onNodeWithTag(tag).assertTextEquals(long)
            assertTrue(onNodeWithTag(tag).getBoundsInRoot().let { it.bottom - it.top } <= onNodeWithTag("button").getBoundsInRoot().let { it.bottom - it.top } + 1.dp, "$tag on one line")
        }
        assertEquals(listOf("button-long", "tool-long"), cutButtonLabels(), "only the long labels are cut")
    }

    // 16.6: pane dividers. A drag of 60 dp widens the pane by 60 dp (from inside the 8 dp grab area, off the line);
    // a drag past the maximum stops there; the filling panel never goes under 320 dp; double-click puts the default
    // back; Left, Right and Home move it; it is a slider "Resize <pane>"; a saved width too large is clamped; the
    // window shrinking takes the fixed panes down first and growing gives their widths back; a reset saves nothing;
    // a drag saves only at its end; the neighbour's scrollbar beside the line wins a press; in Classic and Native.
    @Test
    fun paneDividersResizeWithinTheirLimits() {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = Size(1280f, 600f), density = Density(1f)) {
                    var window by mutableStateOf(1280f)
                    var saved by mutableStateOf(mapOf("right" to 9999f, "elsewhere" to 50f))
                    val leftScroll = ScrollState(0)
                    val slots = listOf(
                        Slot.Fixed("left", 200f, 150f, 360f, "Left pane"),
                        Slot.Fill("fill"),
                        Slot.Fixed("right", 380f, 300f, 600f, "Right pane"),
                    )
                    setContent {
                        HubTheme(skin = skin) {
                            Box(Modifier.width(window.dp).testTag("cols")) {
                                Columns(slots, widths = saved, onWidth = { id, w -> saved = if (w == null) saved - id else saved + (id to w) }) { id ->
                                    Box(Modifier.fillMaxSize().testTag("pane-$id")) {
                                        // The left pane scrolls: its scrollbar is at its right edge, beside the divider.
                                        if (id == "left") ScrollPane(Modifier.fillMaxSize(), leftScroll, scrollbarTag = "left-bar") {
                                            Box(Modifier.fillMaxWidth().height(2000.dp))
                                        }
                                    }
                                }
                            }
                        }
                    }
                    waitForIdle()
                    fun width(id: String) = onNodeWithTag("pane-$id").getBoundsInRoot().let { (it.right - it.left).value }
                    fun drag(id: String, dx: Float, from: Float = 0f) {
                        onNodeWithTag("divider-$id").performMouseInput {
                            moveTo(center + Offset(from, 0f)); press(); moveBy(Offset(dx / 2, 0f)); moveBy(Offset(dx / 2, 0f)); release()
                        }
                        waitForIdle()
                    }
                    // The saved 9999 is clamped to the maximum, 600; an unknown id changes nothing.
                    assertEquals(600f, width("right"), 0.5f)
                    assertEquals(200f, width("left"), 0.5f)
                    // The line: the divider colour, and while hovered the accent in Native, the secondary colour in Classic.
                    fun line() = onRoot().captureToImage().toPixelMap()[200, 300]
                    assertEquals(skin.colors.divider, line())
                    onNodeWithTag("divider-left").performMouseInput { moveTo(center + Offset(3f, 0f)) }
                    waitForIdle()
                    assertEquals(if (skin.style == SkinStyle.Classic) skin.colors.secondary else skin.colors.accent, line())
                    onNodeWithTag("pane-fill").performMouseInput { moveTo(center) }
                    waitForIdle()
                    assertEquals(skin.colors.divider, line())
                    // A press on the left pane's scrollbar right beside the line scrolls it and doesn't resize (16.6 review).
                    val bar = onNodeWithTag("left-bar").getBoundsInRoot()
                    assertTrue(bar.right.value >= 198.5f, "the bar is at the divider, ends at ${bar.right}")
                    onRoot().performMouseInput {
                        moveTo(Offset(bar.right.value - 1f, bar.top.value + 10f)); press(); moveBy(Offset(0f, 20f)); moveBy(Offset(0f, 20f)); release()
                    }
                    waitForIdle()
                    assertTrue(leftScroll.value > 0, "the pane scrolled, at ${leftScroll.value}")
                    assertEquals(200f, width("left"), 0.5f)
                    assertFalse("left" in saved)
                    // A drag from 3 dp right of the line, inside the grab area.
                    drag("left", 60f, from = 3f)
                    assertEquals(260f, width("left"), 0.5f)
                    assertEquals(260f, saved.getValue("left"), 0.5f)
                    // The right pane widens leftwards; past its maximum it stops there.
                    drag("right", 100f)
                    assertEquals(500f, width("right"), 0.5f)
                    drag("right", -400f)
                    assertEquals(600f, width("right"), 0.5f)
                    // Past what leaves the filling panel 320 dp, the left pane stops there.
                    drag("left", 300f)
                    assertTrue(width("fill") >= 319.5f, "the filling panel keeps 320 dp, has ${width("fill")}")
                    assertEquals(1280f - 2f - 320f - 600f, width("left"), 0.5f)
                    // Double-click: the default.
                    onNodeWithTag("divider-left").performMouseInput { doubleClick() }
                    waitForIdle()
                    assertEquals(200f, width("left"), 0.5f)
                    assertFalse("left" in saved, "a reset takes the saved width out")
                    // A drag shows the width at once and saves it only when it ends.
                    onNodeWithTag("divider-left").performMouseInput { moveTo(center); press(); moveBy(Offset(15f, 0f)); moveBy(Offset(15f, 0f)) }
                    waitForIdle()
                    assertEquals(230f, width("left"), 0.5f)
                    assertFalse("left" in saved, "nothing saved mid-drag")
                    onNodeWithTag("divider-left").performMouseInput { release() }
                    waitForIdle()
                    assertEquals(230f, saved.getValue("left"), 0.5f)
                    onNodeWithTag("divider-left").performMouseInput { doubleClick() }
                    waitForIdle()
                    assertEquals(200f, width("left"), 0.5f)
                    // The keys: Right and Left 16 dp (on the right pane, Left widens), Home the default.
                    onNodeWithTag("divider-left").requestFocus()
                    onNodeWithTag("divider-left").performKeyInput { pressKey(Key.DirectionRight); pressKey(Key.DirectionRight) }
                    waitForIdle()
                    assertEquals(232f, width("left"), 0.5f)
                    onNodeWithTag("divider-left").performKeyInput { pressKey(Key.DirectionLeft) }
                    waitForIdle()
                    assertEquals(216f, width("left"), 0.5f)
                    onNodeWithTag("divider-left").performKeyInput { pressKey(Key.MoveHome) }
                    waitForIdle()
                    assertEquals(200f, width("left"), 0.5f)
                    onNodeWithTag("divider-right").requestFocus()
                    onNodeWithTag("divider-right").performKeyInput { pressKey(Key.MoveHome); pressKey(Key.DirectionLeft) }
                    waitForIdle()
                    assertEquals(396f, width("right"), 0.5f)
                    // A slider named for its pane, with the width as its value.
                    onNodeWithTag("divider-right").assertContentDescriptionEquals("Resize Right pane")
                    val range = onNodeWithTag("divider-right").fetchSemanticsNode().config[SemanticsProperties.ProgressBarRangeInfo]
                    assertEquals(396f, range.current, 0.5f)
                    assertEquals(300f, range.range.start, 0.5f)
                    val check = controlProblems("cols")
                    assertTrue(check.visited >= 2 && check.problems.isEmpty(), check.problems.joinToString())
                    // At 960 dp the filling panel still keeps 320: the fixed panes shrink towards their minimums.
                    drag("left", 200f)
                    drag("right", -400f)
                    assertEquals(360f, width("left"), 0.5f)
                    val right = width("right")
                    assertTrue(right > 500f, "the right pane took what was left, $right")
                    window = 960f
                    waitForIdle()
                    assertTrue(width("fill") >= 319.5f, "at 960 the filling panel keeps 320 dp, has ${width("fill")}")
                    assertTrue(width("left") >= 150f - 0.5f && width("right") >= 300f - 0.5f, "not under their minimums")
                    assertTrue(width("left") < 360f && width("right") < right, "both gave some")
                    // The window grows again: the chosen widths come back.
                    window = 1400f
                    waitForIdle()
                    assertEquals(360f, width("left"), 0.5f)
                    assertEquals(right, width("right"), 0.5f)
                    // A reset in a small window gives the default when it grows, not the squeezed width (16.6 review).
                    window = 960f
                    waitForIdle()
                    onNodeWithTag("divider-left").requestFocus()
                    onNodeWithTag("divider-left").performKeyInput { pressKey(Key.MoveHome) }
                    waitForIdle()
                    assertTrue(width("left") <= 200.5f && width("fill") >= 319.5f, "fitted to the small window")
                    assertFalse("left" in saved)
                    window = 1400f
                    waitForIdle()
                    assertEquals(200f, width("left"), 0.5f)
                    // Narrower than the minimums and 320: the panes at their minimums, the filling panel gives, no crash.
                    window = 500f
                    waitForIdle()
                    assertEquals(150f, width("left"), 0.5f)
                    assertEquals(300f, width("right"), 0.5f)
                    window = 200f
                    waitForIdle()
                    onNodeWithTag("divider-left").assertExists()
                }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    // The fitting rule alone: proportional to what each pane can give, at the minimums when nothing more fits.
    @Test
    fun panesShrinkTowardsTheirMinimums() {
        val a = Slot.Fixed("a", 200f, 100f, 400f)
        val b = Slot.Fixed("b", 400f, 300f, 600f)
        assertEquals(mapOf("a" to 200f, "b" to 400f), fitPanes(listOf(a, b), emptyMap(), 700f))
        val half = fitPanes(listOf(a, b), emptyMap(), 500f) // 100 to give of 200 slack: each gives half its slack
        assertEquals(150f, half.getValue("a"), 0.01f)
        assertEquals(350f, half.getValue("b"), 0.01f)
        assertEquals(mapOf("a" to 100f, "b" to 300f), fitPanes(listOf(a, b), emptyMap(), 100f))
    }

    // Task 14.2: a scroll pane shows its bar only while the content doesn't fit, and dragging the bar scrolls.
    @Test
    fun theScrollbarShowsOnlyWhenNeededAndDrags() = bothStyles { skin ->
        var count by mutableStateOf(3)
        val state = ScrollState(0)
        setContent {
            HubTheme(skin = skin) {
                ScrollPane(Modifier.size(200.dp, 200.dp), state, scrollbarTag = "bar") {
                    for (i in 0 until count) Box(Modifier.size(100.dp, 40.dp))
                }
            }
        }
        waitForIdle()
        onNodeWithTag("bar").assertDoesNotExistCompat()
        count = 20
        waitForIdle()
        onNodeWithTag("bar").assertIsDisplayed()
        assertEquals(0, state.value)
        onNodeWithTag("bar").performMouseInput {
            moveTo(Offset(width / 2f, 5f))
            press()
            moveTo(Offset(width / 2f, 100f))
            release()
        }
        waitForIdle()
        assertTrue(state.value > 0, "dragging the bar scrolls, at ${state.value}")
    }

    // Task 14.2: a lazy table gets the same bar.
    @Test
    fun aLongTableHasAScrollbar() = bothStyles { skin ->
        val many = (1..60).map { Person(it, "P$it", "$it") }
        var rows by mutableStateOf(PEOPLE)
        setContent {
            HubTheme(skin = skin) {
                Box(Modifier.size(400.dp, 300.dp)) {
                    Table(
                        rows, key = { it.id }, columns = listOf(TableColumn("Name") { Cell(it.name) }),
                        selection = emptySet(), onSelectionChange = {}, tag = "t", jumpText = { it.name },
                    )
                }
            }
        }
        waitForIdle()
        onNodeWithTag("t-scrollbar").assertDoesNotExistCompat()
        rows = many
        waitForIdle()
        onNodeWithTag("t-scrollbar").assertIsDisplayed()
    }

    // Task 14.5: in the Native skin a text box's right-click menu is drawn by the skin, and its entries work.
    @Test
    fun nativeTextBoxesUseTheSkinsRightClickMenu() = runComposeUiTest {
        var text by mutableStateOf("hello")
        // Headless has no system clipboard: a private AWT one behind the clipboard the text field uses.
        val awt = java.awt.datatransfer.Clipboard("test")
        @OptIn(androidx.compose.ui.ExperimentalComposeUiApi::class)
        val clipboard = object : androidx.compose.ui.platform.Clipboard {
            override suspend fun getClipEntry() = awt.getContents(null)?.let { androidx.compose.ui.platform.ClipEntry(it) }
            override suspend fun setClipEntry(clipEntry: androidx.compose.ui.platform.ClipEntry?) {
                awt.setContents(clipEntry?.nativeClipEntry as? java.awt.datatransfer.Transferable ?: java.awt.datatransfer.StringSelection(""), null)
            }
            override val nativeClipboard get() = awt
        }
        fun copied() = awt.getContents(null)?.getTransferData(java.awt.datatransfer.DataFlavor.stringFlavor) as? String
        setContent {
            androidx.compose.runtime.CompositionLocalProvider(androidx.compose.ui.platform.LocalClipboard provides clipboard) {
                HubTheme(skin = NativeLightSkin) { SkinMenus { TextBox(text, { text = it }, "box") } }
            }
        }
        fun menu(entry: String) {
            onNodeWithTag("box").performMouseInput { rightClick() }
            waitForIdle()
            onNodeWithTag("context-menu").assertIsDisplayed()
            onNodeWithTag("context-menu-$entry").performClick()
            waitForIdle()
        }
        val labels = run {
            onNodeWithTag("box").performMouseInput { rightClick() }
            waitForIdle()
            onAllNodesWithTag("context-menu", useUnmergedTree = true).fetchSemanticsNodes().size.also { assertEquals(1, it) }
        }
        // Esc closes it.
        onNodeWithTag("context-menu").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        onNodeWithTag("context-menu").assertDoesNotExistCompat()
        menu("Select all")
        menu("Copy")
        assertEquals("hello", copied())
        menu("Cut")
        assertEquals("", text)
        menu("Paste")
        assertEquals("hello", text)
        assertEquals(1, labels)
    }
}

/** Runs [block] once in the Classic skin and once in the Native (Fluent) skin, with the same tags, clicks and keys. */
@OptIn(ExperimentalTestApi::class)
internal fun bothStyles(block: ComposeUiTest.(Skin) -> Unit) {
    for (skin in listOf(LightSkin, NativeLightSkin)) {
        try {
            runComposeUiTest { block(skin) }
        } catch (e: Throwable) {
            throw AssertionError("In the ${skin.style} style: ${e.message}", e)
        }
    }
}

@OptIn(ExperimentalTestApi::class)
private fun androidx.compose.ui.test.SemanticsNodeInteraction.assertDoesNotExistCompat() = assertDoesNotExist()
