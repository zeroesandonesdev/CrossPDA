package org.crosspda.hub.desktop

import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.layout.boundsInRoot
import androidx.compose.ui.test.onChild
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.components.accentFillFor
import org.crosspda.hub.desktop.ui.components.legibleFill
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.semantics.Role as UiRole
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.getBoundsInRoot
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.unit.dp
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.platform.ClipboardManager
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.requestFocus
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.test.withKeyDown
import androidx.compose.ui.text.AnnotatedString
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.WallClock
import java.io.File
import java.nio.file.Files
import java.time.LocalDateTime
import java.time.ZoneOffset
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

// Task 3.2 and the hub-app Agenda scenarios, over a store made here:
// Sunday 13 December 2026 at 11:30 UTC, ten repeating events each day so
// a day is taller than the window.

private const val A_TODAY = 20261213
private const val A_NOW_MS = 1_797_161_400_000 // 2026-12-13 11:30 UTC
private val A_WINDOW = Size(1100f, 720f)

private fun atUtc(date: Int, h: Int, m: Int): Long =
    LocalDateTime.of(date / 10000, date / 100 % 100, date % 100, h, m).toInstant(ZoneOffset.UTC).toEpochMilli()

@OptIn(ExperimentalTestApi::class)
class AgendaPanelTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private lateinit var store: PimStore
    private var clock = A_NOW_MS
    private var copied: String? = null
    private val clipboard = object : ClipboardManager {
        override fun getText(): AnnotatedString? = copied?.let { AnnotatedString(it) }
        override fun setText(annotatedString: AnnotatedString) {
            copied = annotatedString.text
        }
    }

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        folders.forEach { it.deleteRecursively() }
    }

    private fun create(item: Item, at: Long): RecordId {
        clock = at
        assertTrue(store.createItem(item))
        clock = A_NOW_MS
        return item.id
    }

    private fun id(title: String): RecordId = store.itemsWithRole(Role.NOTE or Role.TASK or Role.EVENT or Role.CONTACT)
        .first { store.item(it)?.title == title }

    /** The store, and a model that starts on the Agenda. */
    private fun model(): AppModel {
        val dir = Files.createTempDirectory("hub-agenda-ui").toFile().also { folders += it }
        store = PimStore(JvmFiles(), WallClock { clock }, SecureRandomSource, dir.path)
        assertNotEquals(Log.OpenStatus.Failed, store.open().log.status)
        val made = atUtc(20261201, 9, 0)
        for (h in 8..17) {
            create(Item(title = "Slot %02d".format(h), roles = Role.EVENT, startDate = 20261201, startTime = h * 60, endTime = h * 60 + 15, repeatRule = "FREQ=DAILY"), made)
        }
        val lunch = create(Item(title = "Lunch", roles = Role.EVENT, startDate = A_TODAY, startTime = 12 * 60 + 30, endTime = 13 * 60 + 30, location = "Cafe"), made)
        assertTrue(store.tagItem(lunch, "Work"))
        create(Item(title = "Post a letter", roles = Role.TASK, dueDate = A_TODAY), made)
        create(Item(title = "Interview", roles = Role.EVENT, startDate = A_TODAY, startTime = 15 * 60, endTime = 16 * 60, isPrivate = true), made)
        create(Item(title = "Shopping", roles = Role.NOTE), atUtc(A_TODAY, 11, 15))
        return AppModel(store, Any(), today = { A_TODAY }, nowMs = { A_NOW_MS }, zone = { ZoneOffset.UTC }, start = Section.Agenda).also { models += it }
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        repeat(3) {
            model.awaitIdle()
            waitForIdle()
        }
    }

    private fun ComposeUiTest.show(model: AppModel) {
        setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme { HubApp(model) {} } } }
        settle(model)
    }

    private fun rows(model: AppModel, date: Int = A_TODAY) = model.agendaDays.first { it.date == date }.rows.orEmpty()

    // Spec "Default start" and "Now in view": the Agenda first, scrolled to now, today marked.
    @Test
    fun opensOnNow() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        assertEquals(Section.Agenda, model.section)
        onNodeWithTag("now-line").assertIsDisplayed()
        onNodeWithTag("agenda-today-badge").assertIsDisplayed()
        onNodeWithTag("agenda-top").assertTextEquals(longDate(A_TODAY))
        // The undated and due tasks sit under the now line.
        val today = rows(model)
        assertEquals("Post a letter", today[nowLineIndex(today, model.agendaNow)].title)
        onNodeWithTag("status-date").assertTextEquals(longDate(A_TODAY))
    }

    // 16.4: the header as the mock-up: ◀ Now ▶ on the left (Now the accent button, the arrows named for screen
    // readers), the top day's long date on the right, no "Agenda" heading; today's badge "today" on the accent fill;
    // a thin divider under each row; in Classic and Native.
    @Test
    fun theHeaderBadgeAndRowsAsTheMockUp() {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = A_WINDOW) {
                    val model = model()
                    setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme(skin = skin) { HubApp(model) {} } } }
                    settle(model)
                    val c = skin.colors
                    val accent = accentFillFor(c)
                    onAllNodesWithText("Agenda").fetchSemanticsNodes().forEach { n ->
                        assertNull(n.config.getOrNull(SemanticsProperties.TestTag)?.takeIf { it.startsWith("agenda") }, "no Agenda heading")
                    }
                    assertEquals(1, onAllNodesWithText("Agenda").fetchSemanticsNodes().size, "only the icon bar says Agenda")
                    val prev = onNodeWithTag("agenda-prev").getBoundsInRoot()
                    val now = onNodeWithTag("agenda-now").getBoundsInRoot()
                    val next = onNodeWithTag("agenda-next").getBoundsInRoot()
                    val top = onNodeWithTag("agenda-top").getBoundsInRoot()
                    assertTrue(prev.right <= now.left && now.right <= next.left && next.right < top.left, "◀ Now ▶ then the date")
                    val panel = onNodeWithTag("agenda").getBoundsInRoot()
                    assertTrue(panel.right - top.right < 40.dp, "the date on the right")
                    onNodeWithTag("agenda-top").assertTextEquals(longDate(A_TODAY))
                    val isButton = SemanticsMatcher.expectValue(SemanticsProperties.Role, UiRole.Button)
                    onNodeWithTag("agenda-prev").assert(isButton).assertContentDescriptionEquals("Previous day")
                    onNodeWithTag("agenda-next").assert(isButton).assertContentDescriptionEquals("Next day")
                    onNodeWithTag("agenda-now").assert(isButton).assertTextEquals("Now")
                    fun share(tag: String, color: androidx.compose.ui.graphics.Color): Float {
                        val m = onNodeWithTag(tag).captureToImage().toPixelMap()
                        var n = 0
                        for (y in 0 until m.height) for (x in 0 until m.width) if (m[x, y] == color) n++
                        return n.toFloat() / (m.width * m.height)
                    }
                    assertTrue(share("agenda-now", accent) > 0.5f, "Now is the accent button")
                    assertTrue(share("agenda-prev", accent) == 0f, "the arrows are plain")
                    onNodeWithTag("agenda-today-badge", useUnmergedTree = true).onChild().assertTextEquals("today")
                    assertTrue(share("agenda-today-badge", accent) > 0.5f, "the badge is on the accent fill")
                    assertTrue(share("agenda-today-badge", legibleFill(c.today, c.onAccent, c)) == 0f, "not the today colour")
                    // The row's outer bottom pixel row (its whole box, wherever the tag sits in its modifiers) is the divider colour.
                    val shot = onRoot().captureToImage().toPixelMap()
                    val info = onNodeWithTag("agenda-row-$A_TODAY-Lunch").fetchSemanticsNode().layoutInfo
                    val outer = info.getModifierInfo().map { it.coordinates }.filter { it.isAttached }.maxBy { it.size.height }.boundsInRoot()
                    val y = outer.bottom.toInt() - 1
                    val across = (outer.left.toInt() until outer.right.toInt())
                    assertTrue(across.count { shot[it, y] == c.divider } > across.count() * 3 / 4, "a divider under the row")
                }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    // Spec "Moving a day": [>] shows tomorrow at the top, Now comes back to now.
    @Test
    fun movingADay() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        onNodeWithTag("agenda-next").performClick()
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(20261214))
        onNodeWithTag("agenda-prev").performClick()
        settle(model)
        onNodeWithTag("agenda-prev").performClick()
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(20261212))
        onNodeWithTag("agenda-now").performClick()
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(A_TODAY))
        onNodeWithTag("now-line").assertIsDisplayed()
    }

    // Only the days near the view are built; scrolling builds the rest.
    @Test
    fun daysAreBuiltAsTheyComeNear() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        assertEquals((20261206..20261220).toList(), model.agendaDays.map { it.date })
        assertNull(model.agendaDays.first().rows)
        assertNotNull(model.agendaDays.first { it.date == A_TODAY }.rows)
        repeat(7) {
            onNodeWithTag("agenda-next").performClick()
            settle(model)
        }
        // The last day can't reach the top (nothing after it), but it is built.
        assertNotNull(model.agendaDays.last().rows)
        assertEquals(10, model.agendaDays.last().rows!!.size)
    }

    // 16.12: Ctrl+F opens a find bar over the timeline. Typing picks the first match at or after the top of the
    // view, Enter the next, Shift+Enter the one before; "No match" when none has it (a hidden private entry never
    // does); Escape closes the bar and the line found stays picked. In Classic and Native.
    @Test
    fun theFindBarFindsLines() {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = A_WINDOW) {
                    val model = model()
                    create(Item(title = "Lunch with Mum and Dad", roles = Role.EVENT, startDate = 20261214, startTime = 13 * 60, endTime = 14 * 60), atUtc(20261201, 9, 0))
                    model.reload()
                    setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme(skin = skin) { HubApp(model) {} } } }
                    settle(model)
                    onNodeWithTag("agenda-find-bar").assertDoesNotExist()
                    onRoot().performKeyInput { keyDown(Key.CtrlLeft); pressKey(Key.F); keyUp(Key.CtrlLeft) }
                    settle(model)
                    onNodeWithTag("agenda-find-bar").assertIsDisplayed()
                    waitUntil(timeoutMillis = 5_000) { focusedTag() == "agenda-find" }
                    val check = controlProblems("agenda-find-bar")
                    assertTrue(check.visited >= 4 && check.problems.isEmpty(), check.problems.joinToString())
                    onNodeWithTag("agenda-find").performTextInput("lunch")
                    settle(model)
                    assertEquals(AgendaPick(A_TODAY, rows(model).first { it.title == "Lunch" }.key), model.agendaPick)
                    onNodeWithTag("agenda-find").performKeyInput { pressKey(Key.Enter) }
                    settle(model)
                    assertEquals(20261214, model.agendaPick?.date)
                    assertEquals("Lunch with Mum and Dad", rows(model, 20261214).first { it.key == model.agendaPick?.key }.title)
                    onNodeWithTag("agenda-row-20261214-Lunch with Mum and Dad").assertIsDisplayed()
                    onNodeWithTag("agenda-find").performKeyInput { keyDown(Key.ShiftLeft); pressKey(Key.Enter); keyUp(Key.ShiftLeft) }
                    settle(model)
                    assertEquals(A_TODAY, model.agendaPick?.date)
                    onNodeWithTag("agenda-find-next").performClick()
                    settle(model)
                    assertEquals(20261214, model.agendaPick?.date)
                    // Escape closes the bar; the line found stays picked and the timeline has the keys.
                    onNodeWithTag("agenda-find").performKeyInput { pressKey(Key.Escape) }
                    settle(model)
                    onNodeWithTag("agenda-find-bar").assertDoesNotExist()
                    assertEquals(20261214, model.agendaPick?.date)
                    assertEquals("agenda", focusedTag())
                    // A hidden private entry is never found.
                    var result: PinResult? = null
                    model.setPin(null, "1234", "1234") { result = it }
                    settle(model)
                    assertEquals(PinResult.Ok, result)
                    onNodeWithTag("tool-find").performClick()
                    settle(model)
                    onNodeWithTag("agenda-find").performTextInput("interview")
                    settle(model)
                    onNodeWithTag("agenda-find-none").assertTextEquals("No match")
                    onNodeWithTag("agenda-find-close").performClick()
                    settle(model)
                    onNodeWithTag("agenda-find-bar").assertDoesNotExist()
                }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    // 16.12 review: Enter on ▲ presses it (the previous match) and on ✕ closes the bar; Enter steps only in the box.
    // The bar closes when another screen is shown, so coming back the timeline has the keys, not the box.
    @Test
    fun theFindBarsButtonsAndLeavingTheAgenda() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        create(Item(title = "Lunch with Mum and Dad", roles = Role.EVENT, startDate = 20261214, startTime = 13 * 60, endTime = 14 * 60), atUtc(20261201, 9, 0))
        model.reload()
        show(model)
        onNodeWithTag("tool-find").performClick()
        settle(model)
        onNodeWithTag("agenda-find").performTextInput("lunch")
        settle(model)
        onNodeWithTag("agenda-find").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        assertEquals(20261214, model.agendaPick?.date)
        onNodeWithTag("agenda-find-prev").requestFocus()
        onNodeWithTag("agenda-find-prev").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        assertEquals(A_TODAY, model.agendaPick?.date) // the previous match, not the next
        onNodeWithTag("agenda-find-close").requestFocus()
        onNodeWithTag("agenda-find-close").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        onNodeWithTag("agenda-find-bar").assertDoesNotExist()
        assertEquals(A_TODAY, model.agendaPick?.date)

        // Open, type, go to Tasks and come back: the bar is closed and the timeline has the focus.
        onRoot().performKeyInput { keyDown(Key.CtrlLeft); pressKey(Key.F); keyUp(Key.CtrlLeft) }
        settle(model)
        onNodeWithTag("agenda-find").performTextInput("post")
        settle(model)
        model.show(Section.Tasks)
        settle(model)
        model.show(Section.Agenda)
        settle(model)
        onNodeWithTag("agenda-find-bar").assertDoesNotExist()
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "agenda" }
        // Find again opens an empty bar with the focus in its box.
        onNodeWithTag("tool-find").performClick()
        settle(model)
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "agenda-find" }
        onNodeWithTag("agenda-find").assertTextEquals("")
    }

    // Spec "Private entry hidden"; with no PIN it shows, locked.
    @Test
    fun privateEntryHiddenWhileLocked() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        assertTrue(rows(model).first { it.title == "Interview" }.locked)
        var result: PinResult? = null
        model.setPin(null, "1234", "1234") { result = it }
        settle(model)
        assertEquals(PinResult.Ok, result)
        assertTrue(rows(model).none { it.title == "Interview" })
        onNodeWithTag("agenda-row-$A_TODAY-Interview").assertDoesNotExist()
    }

    // Spec "Selecting without opening": the status bar shows time, place and category.
    @Test
    fun selectingWithoutOpening() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        onNodeWithTag("agenda-row-$A_TODAY-Lunch").performClick()
        settle(model)
        assertEquals(Section.Agenda, model.section)
        onNodeWithTag("status-selection").assertTextContains("12:30", substring = true)
        onNodeWithTag("status-selection").assertTextContains("Cafe", substring = true)
        onNodeWithTag("status-selection").assertTextContains("Work", substring = true)
        onNodeWithTag("status-position").assertTextContains("of", substring = true)
    }

    // A double click opens an event in its edit window, over its day in the Calendar.
    @Test
    fun doubleClickOpensInItsScreen() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        onNodeWithTag("agenda-row-$A_TODAY-Lunch").performMouseInput { doubleClick() }
        settle(model)
        assertEquals(Section.Calendar, model.section)
        assertEquals(CalendarView.Day, model.calendarView)
        assertEquals(A_TODAY, model.calendarDate)
        assertEquals("Lunch", model.selected?.title)
        assertEquals("Lunch", model.eventWindow?.item?.title)
        onNodeWithTag("event-title").assertTextEquals("Lunch")
    }

    // Enter (and Ctrl+E) on the picked line opens it: a task in Tasks.
    @Test
    fun enterOpensThePickedLine() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        onNodeWithTag("agenda-row-$A_TODAY-Post a letter").performClick()
        settle(model)
        onNodeWithTag("agenda").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        assertEquals(Section.Tasks, model.section)
        assertEquals("Post a letter", model.selected?.title)
        // The task opens in its edit window (redesign group 5).
        assertEquals("Post a letter", model.itemWindow?.item?.title)
        onNodeWithTag("task-window-cancel").performClick()
        settle(model)

        onNodeWithTag("section-Agenda").performClick()
        settle(model)
        onNodeWithTag("agenda-row-$A_TODAY-Note added: Shopping").performClick()
        settle(model)
        onNodeWithTag("agenda").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.E) } }
        settle(model)
        assertEquals(Section.Notes, model.section)
        assertEquals("Shopping", model.selected?.title)
    }

    // Spec "Ticking off from the Agenda": the task is done, through the Tasks screen's edit.
    @Test
    fun tickingOffFromTheAgenda() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        val task = id("Post a letter")
        onNodeWithTag("agenda-row-$A_TODAY-Post a letter-check").performClick()
        settle(model)
        assertTrue(store.item(task)!!.done)
        val done = rows(model).single { it.item == task }
        assertEquals(AgendaEntry.Kind.TaskDone, done.kind)
        assertEquals(true, done.checked)
        // Ticked back on.
        onNodeWithTag("agenda-row-$A_TODAY-Post a letter-check").performClick()
        settle(model)
        assertFalse(store.item(task)!!.done)
    }

    // Delete and Copy act on the picked line; a repeating event isn't deleted from here.
    @Test
    fun deleteAndCopyActOnThePick() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        val note = id("Shopping")
        onNodeWithTag("agenda-row-$A_TODAY-Note added: Shopping").performClick()
        settle(model)
        onNodeWithTag("agenda").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.C) } }
        assertEquals("Note added: Shopping", copied)
        onNodeWithTag("agenda").performKeyInput { pressKey(Key.Delete) }
        settle(model)
        assertNull(store.itemsWithRole(Role.NOTE).firstOrNull { it == note })
        assertNull(model.agendaPick)

        onNodeWithTag("agenda-row-$A_TODAY-Slot 11").performClick()
        settle(model)
        onNodeWithTag("agenda").performKeyInput { pressKey(Key.Delete) }
        settle(model)
        assertEquals(1, rows(model).count { it.title == "Slot 11" })
        assertEquals(AGENDA_REPEAT_DELETE, model.editError)
    }

    // A repeating task ticks as on the device (PimScreen::tickTask): its missed date first, then the next,
    // from whichever line was ticked; a later date's line ticks that date when none is missed.
    @Test
    fun repeatingTasksTickTheMissedThenTheNextDate() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        val cat = create(Item(title = "Feed cat", roles = Role.TASK, dueDate = 20261208, repeatRule = "FREQ=DAILY"), atUtc(20261201, 9, 0))
        val bins = create(Item(title = "Bins", roles = Role.TASK, dueDate = 20261215, repeatRule = "FREQ=WEEKLY"), atUtc(20261201, 9, 0))
        show(model)
        assertTrue(rows(model, 20261212).any { it.item == cat }) // its missed date
        onNodeWithTag("agenda-row-$A_TODAY-Feed cat-check").performClick()
        settle(model)
        assertEquals(20261212, store.item(cat)!!.lastHandled)
        // Now also listed as done at 11:30 (its last completion); the open line is the second, under the now line.
        onAllNodesWithTag("agenda-row-$A_TODAY-Feed cat-check")[1].performClick()
        settle(model)
        assertEquals(A_TODAY, store.item(cat)!!.lastHandled)

        // None missed: the line two days on ticks that date.
        repeat(2) {
            onNodeWithTag("agenda-next").performClick()
            settle(model)
        }
        onNodeWithTag("agenda-row-20261215-Bins-check").performClick()
        settle(model)
        assertEquals(20261215, store.item(bins)!!.lastHandled)
        assertNotNull(store.item(bins)!!.completedAt)
    }

    // Delete refuses a repeating task as it does a repeating event.
    @Test
    fun deleteRefusesARepeatingTask() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        val cat = create(Item(title = "Feed cat", roles = Role.TASK, dueDate = A_TODAY, repeatRule = "FREQ=DAILY"), atUtc(20261201, 9, 0))
        show(model)
        onNodeWithTag("agenda-row-$A_TODAY-Feed cat").performClick()
        settle(model)
        onNodeWithTag("agenda").performKeyInput { pressKey(Key.Delete) }
        settle(model)
        assertNull(store.item(cat)!!.trashedAt)
        assertEquals(AGENDA_REPEAT_DELETE, model.editError)
    }

    // The timeline has the keys as soon as the Agenda opens: Down picks a line without a click.
    @Test
    fun arrowKeysWorkWithoutAClick() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        assertNull(model.agendaPick)
        onRoot().performKeyInput { pressKey(Key.DirectionDown) }
        settle(model)
        assertNotNull(model.agendaPick)
        val first = model.agendaPick
        onRoot().performKeyInput { pressKey(Key.DirectionDown) }
        settle(model)
        assertNotEquals(first, model.agendaPick)
    }

    // Coming back to the Agenda shows now again.
    @Test
    fun reenteringScrollsToNow() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        repeat(3) {
            onNodeWithTag("agenda-next").performClick()
            settle(model)
        }
        onNodeWithTag("agenda-top").assertTextEquals(longDate(20261216))
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        onNodeWithTag("section-Agenda").performClick()
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(A_TODAY))
        onNodeWithTag("now-line").assertIsDisplayed()
    }

    // Ctrl+T, Alt+Left and Alt+Right from the frame move the Agenda.
    @Test
    fun frameKeysMoveTheAgenda() = runSkikoComposeUiTest(size = A_WINDOW) {
        val model = model()
        show(model)
        onRoot().performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionRight) } }
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(20261214))
        onRoot().performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionLeft) } }
        onRoot().performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionLeft) } }
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(20261212))
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.T) } }
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(A_TODAY))
        // The timeline focused, the keys still reach the frame.
        onNodeWithTag("agenda").requestFocus()
        onNodeWithTag("agenda").performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionRight) } }
        settle(model)
        onNodeWithTag("agenda-top").assertTextEquals(longDate(20261214))
    }
}
