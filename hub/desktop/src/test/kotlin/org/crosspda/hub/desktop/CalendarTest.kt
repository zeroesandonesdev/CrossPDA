package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.skin.HubTheme
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.click
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.LabelledText
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.WallClock
import org.crosspda.hub.sync.HubSession
import org.crosspda.hub.sync.HubSync
import java.io.File
import java.time.ZoneId
import java.nio.file.Files
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertNotEquals
import kotlin.test.assertTrue

private val CAL_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

private object CalClock : WallClock {
    override fun nowMs() = 1_798_804_800_000
}

private const val CAL_TODAY = 20270105

/** The app window's size (Main.kt: 1100 x 720 dp, at density 1 here). */
private val WINDOW = Size(1100f, 720f)

/** The PC's zone in these tests, never the host's. */
private val LONDON: ZoneId = ZoneId.of("Europe/London")

/**
 * The Calendar (redesign group 4) and its event edit window, from task 9.3,
 * with the `repeats` fixture: Training every Tuesday and Thursday
 * 18:00-19:00 from 2027-01-05, the 7th deleted and the 12th changed to
 * 17:00; "Bins out" weekly from the 5th, the 5th handled.
 */
@OptIn(ExperimentalTestApi::class)
class CalendarTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private lateinit var dir: File
    private lateinit var store: PimStore
    private lateinit var sync: HubSync

    private val series = RecordId.parse("214c1ff0074a0bf4ed258c9639ff05d2")!!
    private val changed12th = RecordId.parse("ffb6a7bb1819f4574a21d811666ffc7e")!!

    @AfterTest
    fun cleanUp() {
        models.forEach { it.close() }
        folders.forEach { it.deleteRecursively() }
    }

    private fun openStore(): PimStore = PimStore(JvmFiles(), CalClock, SecureRandomSource, dir.path).also {
        assertNotEquals(Log.OpenStatus.Failed, it.open().log.status)
    }

    private fun model(fixture: String = "repeats", lock: Any = Any(), zone: ZoneId = LONDON): AppModel {
        dir = Files.createTempDirectory("hub-cal").toFile().also { folders += it }
        CAL_FIXTURES.resolve("logs/$fixture.log").copyTo(File(dir, "records-1.log"))
        store = openStore()
        val peers = SyncFile(JvmFiles(), dir.path, store.clock) { store.copyId }
        assertTrue(peers.open())
        sync = HubSync(store, peers) { CAL_TODAY }
        return AppModel(store, lock, sync, today = { CAL_TODAY }, nowMs = { CalClock.nowMs() }, zone = { zone }).also { models += it }
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        model.awaitIdle()
        waitForIdle()
        model.awaitIdle()
        waitForIdle()
    }

    private fun ComposeUiTest.afterPause(model: AppModel) {
        mainClock.advanceTimeBy(SAVE_DELAY_MS + 200)
        settle(model)
    }

    /** The Calendar, in Month view unless [view] says otherwise. */
    private fun ComposeUiTest.calendar(model: AppModel, view: CalendarView = CalendarView.Month) {
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        onNodeWithTag("cal-view-${view.ordinal}").performClick()
        settle(model)
    }

    /** Double-clicks [tag] (an entry opens in its window; a day opens in Day). */
    private fun ComposeUiTest.open(model: AppModel, tag: String) {
        shown(tag).performMouseInput { doubleClick() }
        settle(model)
    }

    /** A click on a Month day's corner, clear of its entries. */
    private fun ComposeUiTest.pickDay(model: AppModel, date: Int, double: Boolean = false) {
        onNodeWithTag("day-$date").performMouseInput { if (double) doubleClick(Offset(3f, 3f)) else click(Offset(3f, 3f)) }
        settle(model)
    }

    /** Into view first: the edit window's page and the hour grid scroll. */
    private fun ComposeUiTest.shown(tag: String) = onNodeWithTag(tag).also { n -> runCatching { n.performScrollTo() } }

    private fun ComposeUiTest.type(tag: String, text: String) {
        shown(tag).performTextReplacement(text)
        waitForIdle()
    }

    private fun ComposeUiTest.press(model: AppModel, tag: String) {
        shown(tag).performClick()
        settle(model)
    }

    /** A value box (a contact's birthday): typed, then Set. */
    private fun ComposeUiTest.set(model: AppModel, tag: String, text: String) {
        onNodeWithTag(tag).performTextReplacement(text)
        onNodeWithTag("$tag-set").performClick()
        settle(model)
    }

    /** OK in the event window; for a repeating event's date then [scope] ("scope-only" or "scope-all"). */
    private fun ComposeUiTest.ok(model: AppModel, scope: String? = null) {
        press(model, "event-window-ok")
        if (scope != null) press(model, scope)
    }

    private fun entries(model: AppModel, date: Int) = model.calendarDays.first { it.date == date }.entries


    private fun beginSession(): Pair<() -> Unit, () -> Unit> {
        val session = sync.session(RecordId.random(SecureRandomSource))
        val begin = HubSync::class.java.getMethod("begin\$crosspda_hub_shared", HubSession::class.java)
        val end = HubSync::class.java.getMethod("end\$crosspda_hub_shared", HubSession::class.java)
        return { assertEquals(true, begin.invoke(sync, session)) } to { end.invoke(sync, session) }
    }

    /** A change written to the store as a sync would. */
    private fun syncWrites(model: AppModel, id: RecordId, change: (Item) -> Unit) {
        model.awaitIdle()
        val item = store.item(id)!!
        change(item)
        assertTrue(store.saveItem(item))
    }


    @Test
    fun monthAndDayShowTheExpandedOccurrences() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model, CalendarView.Day)
        // The Calendar opens in Day view on today.
        onNodeWithTag("cal-title").assertTextEquals("Tue 5 January 2027")
        onNodeWithTag("cal-view-2").performClick()
        settle(model)
        onNodeWithTag("cal-title").assertTextEquals("January 2027")
        assertEquals(listOf("18:00 Training"), entries(model, 20270105).map { it.text })
        assertTrue(entries(model, 20270107).isEmpty()) // the deleted occurrence
        // The changed occurrence shows its own time, as its own item, in place of the series' date.
        val twelfth = entries(model, 20270112).single()
        assertEquals("17:00 Training", twelfth.text)
        assertEquals(changed12th, twelfth.item)
        assertEquals(false, twelfth.repeating)
        for (d in listOf(20270114, 20270119, 20270121, 20270126, 20270128)) {
            assertEquals(series, entries(model, d).single().item, "$d")
        }
        // Six weeks from the Monday before the 1st.
        assertEquals(42, model.calendarDays.size)
        assertEquals(20261228, model.calendarDays.first().date)
        onNodeWithTag("entry-20270112-17:00 Training").assertIsDisplayed()

        // A click picks a day; a double click opens it in Day.
        pickDay(model, 20270112)
        assertEquals(20270112, model.calendarDate)
        assertEquals(CalendarView.Month, model.calendarView)
        pickDay(model, 20270112, double = true)
        assertEquals(CalendarView.Day, model.calendarView)
        onNodeWithTag("cal-title").assertTextEquals("Tue 12 January 2027")
        onNodeWithTag("entry-20270112-17:00 Training").performScrollTo().assertIsDisplayed()
        press(model, "cal-next")
        assertEquals(20270113, model.calendarDate)
        onNodeWithTag("cal-view-2").performClick()
        press(model, "cal-next")
        onNodeWithTag("cal-title").assertTextEquals("February 2027")
        assertEquals(series, entries(model, 20270202).single().item)

        // Tasks mode: the weekly task after its handled date, and no events.
        onNodeWithTag("cal-today").performClick()
        press(model, "cal-mode-1")
        assertEquals(CalendarMode.Tasks, model.calendarMode)
        assertEquals(listOf("Bins out"), entries(model, 20270112).map { it.text })
        assertTrue(entries(model, 20270105).isEmpty())
        assertTrue(entries(model, 20270114).isEmpty())
        // New makes a to-do due on the day shown.
        pickDay(model, 20270120)
        onNodeWithTag("new-item").assertTextEquals("New to-do")
        press(model, "new-item")
        val todo = store.item(model.selected!!.id)!!
        assertTrue(todo.has(Role.TASK))
        assertEquals(20270120, todo.dueDate)
        assertNull(model.eventWindow)
    }

    @Test
    fun oneOccurrenceOrTheWholeSeries() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270119-18:00 Training")
        assertEquals(20270119, model.selectedOccurrence)
        onNodeWithTag("event-window").assertIsDisplayed()
        onNodeWithTag("event-start").assertTextEquals("18:00")
        onNodeWithTag("event-date").assertTextEquals("2027-01-19")

        // Only this date: nothing is copied until the change is saved (as the device).
        type("event-start", "07:00")
        press(model, "event-window-ok")
        onNodeWithTag("scope-only").assertIsDisplayed()
        assertEquals(series, store.eventOccurrences(20270119, 20270119).single().item)
        press(model, "scope-only")
        assertNull(model.eventWindow)
        // The change made the date's copy, with the change, and opened it.
        val copy = model.selected!!
        assertNotEquals(series, copy.id)
        assertEquals(series, model.selectedSeriesOf)
        assertEquals(listOf(copy.id), store.eventOccurrences(20270119, 20270119).map { it.item })
        assertEquals(7 * 60, store.item(copy.id)!!.startTime)
        assertEquals(8 * 60, store.item(copy.id)!!.endTime) // the length kept
        assertEquals(18 * 60, store.item(series)!!.startTime)
        assertEquals(18 * 60, store.eventOccurrences(20270126, 20270126).single().startTime)

        // Typing for one date also goes to a copy, never the series.
        open(model, "entry-20270126-18:00 Training")
        type("event-title", "Training (away)")
        ok(model, "scope-only")
        assertEquals("Training", store.item(series)!!.title)
        val copy26 = store.changedOccurrence(series, 20270126)!!
        assertEquals("Training (away)", store.item(copy26)!!.title)
        assertEquals(copy26, model.selected!!.id)

        // All dates: the series itself.
        open(model, "entry-20270121-18:00 Training")
        type("event-location", "Gym")
        ok(model, "scope-all")
        assertEquals("Gym", store.item(series)!!.location)
        assertEquals("", store.item(copy.id)!!.location)
        assertEquals("Gym", openStore().item(series)!!.location)
    }

    // Nothing of a repeating event's date is saved until the user says which dates.
    @Test
    fun theDatesAreAskedBeforeAnythingIsSaved() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270119-18:00 Training")
        type("event-location", "Gym")
        press(model, "event-window-ok")
        onNodeWithTag("scope-text").assertIsDisplayed()
        onNodeWithTag("event-window-ok").assertIsNotEnabled()
        assertEquals("", store.item(series)!!.location)
        assertNull(store.changedOccurrence(series, 20270119))
        // Back keeps editing; asked again on OK.
        press(model, "scope-back")
        onNodeWithTag("scope-only").assertDoesNotExist()
        onNodeWithTag("event-window-ok").assertIsEnabled()
        // Private belongs to every date: Only is not offered.
        press(model, "private")
        press(model, "event-window-ok")
        onNodeWithTag("scope-only").assertIsNotEnabled()
        onNodeWithTag("scope-why").assertIsDisplayed()
        assertEquals("", store.item(series)!!.location)
        press(model, "scope-all")
        assertEquals("Gym", store.item(series)!!.location)
        assertTrue(store.item(series)!!.isPrivate)
    }

    @Test
    fun movingTheSeriesMovesItsDays() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270121-18:00 Training")
        // Thursday the 21st to Friday the 22nd: Tuesdays and Thursdays become Wednesdays and Fridays.
        type("event-date", "2027-01-22")
        onNodeWithTag("event-end-date").assertTextEquals("2027-01-22") // the end follows, keeping one day
        ok(model, "scope-all")
        assertEquals(null, store.item(series)!!.endDate)
        // The occurrence shown moved with it, so a second correction counts from the 22nd.
        assertEquals(20270122, model.selectedOccurrence)
        val s = store.item(series)!!
        assertEquals(20270106, s.startDate)
        assertEquals(listOf(20270108), s.excludedDates)
        // The changed occurrence keeps its own day and replaces the moved date (the 13th).
        assertEquals(
            listOf(20270106, 20270112, 20270115, 20270120, 20270122, 20270127, 20270129),
            store.eventOccurrences(20270101, 20270131).map { it.date },
        )
        assertEquals(changed12th, store.eventOccurrences(20270112, 20270112).single().item)
        open(model, "entry-20270122-18:00 Training")
        onNodeWithTag("event-date").assertTextEquals("2027-01-22")
        type("event-date", "2027-01-23") // Friday to Saturday: one more day
        ok(model, "scope-all")
        assertEquals(null, store.item(series)!!.endDate)
        assertEquals(20270107, store.item(series)!!.startDate)
        assertEquals(20270123, model.selectedOccurrence)
    }

    @Test
    fun aSeriesASyncMovedIsNotMovedFromAStaleDate() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270121-18:00 Training")
        // A sync moves the series to Mondays and Wednesdays; the window still shows Thursday the 21st.
        model.awaitIdle()
        val moved = store.item(series)!!
        moved.repeatRule = "FREQ=WEEKLY;BYDAY=MO,WE"
        moved.startDate = 20270104
        moved.endDate = moved.endDate?.let { 20270104 }
        assertTrue(store.saveItem(moved))
        type("event-date", "2027-01-22")
        type("event-location", "Gym")
        ok(model, "scope-all")
        // Refused before anything is written: neither the move nor the location, and the window stays with the reason.
        assertEquals(20270104, store.item(series)!!.startDate)
        assertEquals("", store.item(series)!!.location)
        assertTrue(model.editError!!.contains("changed on another copy"))
        onNodeWithTag("event-problem").assertTextEquals("the dates were changed on another copy; open the date again")
        onNodeWithTag("event-location").assertTextEquals("Gym")
        press(model, "event-window-cancel")
        assertNull(model.eventWindow)
        assertTrue(model.editError!!.contains("changed on another copy")) // still shown
    }

    @Test
    fun deletingOneDate() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270114-18:00 Training")
        press(model, "delete-only")
        assertNull(model.eventWindow)
        assertTrue(store.eventOccurrences(20270114, 20270114).isEmpty())
        assertEquals(1, store.eventOccurrences(20270121, 20270121).size)
        assertTrue(entries(model, 20270114).isEmpty())
        assertEquals(null, model.selected)
    }

    @Test
    fun aNewEventIsEditedAndRoundTrips() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        pickDay(model, 20270120)
        press(model, "new-item")
        // The new event opens in its window.
        onNodeWithTag("event-window").assertIsDisplayed()
        val id = model.selected!!.id
        assertEquals(id, model.eventWindow!!.item.id)
        assertEquals(20270120, store.item(id)!!.startDate)
        assertEquals(9 * 60, store.item(id)!!.startTime)
        type("event-title", "Dentist")
        type("event-start", "10:30")
        type("event-end", "11:15")
        press(model, "repeat-Monthly")
        ok(model)
        val back = openStore().item(id)!!
        assertEquals("Dentist", back.title)
        assertEquals(10 * 60 + 30, back.startTime)
        assertEquals(11 * 60 + 15, back.endTime)
        assertEquals("FREQ=MONTHLY", back.repeatRule)
        assertEquals(listOf("10:30 Dentist"), entries(model, 20270120).map { it.text }.filter { "Dentist" in it })
        // An end before the start is refused in the window; nothing is saved.
        open(model, "entry-20270120-10:30 Dentist")
        type("event-end", "09:00")
        press(model, "event-window-ok")
        onNodeWithTag("event-problem").assertTextEquals("The end must be after the start")
        onNodeWithTag("scope-only").assertDoesNotExist()
        assertEquals(11 * 60 + 15, store.item(id)!!.endTime)
        press(model, "event-window-cancel")
        // All day, then a start time again.
        open(model, "entry-20270120-10:30 Dentist")
        press(model, "event-allday")
        ok(model, "scope-all")
        assertEquals(true, store.item(id)!!.allDay)
        assertEquals(null, store.item(id)!!.startTime)
        open(model, "entry-20270120-Dentist")
        press(model, "event-allday")
        onNodeWithTag("event-start").assertTextEquals("09:00")
        ok(model, "scope-all")
        assertEquals(9 * 60, store.item(id)!!.startTime)
    }

    // Every field the record format has for an event goes through the window.
    @Test
    fun theWindowSavesEveryField() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        pickDay(model, 20270120)
        press(model, "new-item")
        val id = model.selected!!.id
        type("event-title", "Conference")
        type("event-date", "2027-01-21")
        type("event-end-date", "2027-01-22") // over two days
        type("event-start", "08:30")
        type("event-end", "17:00")
        type("event-location", "Leeds")
        press(model, "alarm-15")
        press(model, "alarm-1440")
        type("tag-input", "Work")
        onNodeWithTag("tag-input").performKeyInput { pressKey(Key.Enter) }
        press(model, "private")
        press(model, "event-page-1")
        type("event-body", "Bring the badge.")
        ok(model)
        val e = openStore().item(id)!!
        assertEquals("Conference", e.title)
        assertEquals("Bring the badge.", e.body)
        assertEquals(20270121, e.startDate)
        assertEquals(20270122, e.endDate)
        assertEquals(8 * 60 + 30, e.startTime)
        assertEquals(17 * 60, e.endTime)
        assertEquals("Leeds", e.location)
        assertEquals(listOf(15L, 1440L), e.alarms)
        assertTrue(e.isPrivate)
        assertEquals(listOf("Work"), store.tagsOf(id).map { store.tag(it)!!.name })
        // It shows on both days, and opens with what was saved.
        assertTrue(entries(model, 20270122).any { it.item == id })
        model.openEventWindow(id)
        settle(model)
        onNodeWithTag("event-location").assertTextEquals("Leeds")
        onNodeWithTag("event-end-date").assertTextEquals("2027-01-22")
        // A tag and a reminder removed, back to one day.
        press(model, "tag-remove-Work")
        press(model, "alarm-15")
        type("event-end-date", "2027-01-21")
        ok(model)
        val after = store.item(id)!!
        assertEquals(listOf(1440L), after.alarms)
        assertEquals(null, after.endDate)
        assertTrue(store.tagsOf(id).isEmpty())
        // A cleared end time is removed (an event may have a start and no end).
        model.openEventWindow(id)
        settle(model)
        type("event-end", "")
        ok(model)
        assertEquals(null, store.item(id)!!.endTime)
        assertEquals(8 * 60 + 30, store.item(id)!!.startTime)
    }

    // Spec "Cancel keeps the item unchanged", for an event; closing with changes asks first.
    @Test
    fun cancelKeepsTheEventUnchanged() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        assertTrue(store.createItem(Item(title = "Kit list", roles = Role.NOTE)))
        val before = store.item(changed12th)!!.deepCopy()
        open(model, "entry-20270112-17:00 Training")
        type("event-title", "Swimming")
        type("event-location", "Pool")
        press(model, "alarm-15")
        press(model, "private")
        type("tag-input", "Sport")
        press(model, "tag-add")
        press(model, "event-page-2")
        press(model, "link-existing")
        press(model, "hit-Kit list")
        onNodeWithTag("linked-Kit list").assertIsDisplayed()
        press(model, "event-window-cancel")
        assertNull(model.eventWindow)
        val after = store.item(changed12th)!!
        assertEquals(listOf(before.title, before.location, before.alarms, before.isPrivate), listOf(after.title, after.location, after.alarms, after.isPrivate))
        assertEquals(before.changed, after.changed)
        assertTrue(store.tagsOf(changed12th).isEmpty())
        assertTrue(store.linksOf(changed12th).none { it.type == org.crosspda.hub.store.LinkType.Attached })
        // Closing with changes asks; Discard leaves it as it was, Save saves.
        open(model, "entry-20270112-17:00 Training")
        type("event-location", "Pool")
        press(model, "event-window-close")
        press(model, "event-window-ask-discard")
        assertEquals("", store.item(changed12th)!!.location)
        open(model, "entry-20270112-17:00 Training")
        type("event-location", "Pool")
        press(model, "event-window-close")
        press(model, "event-window-ask-save")
        assertEquals("Pool", store.item(changed12th)!!.location)
    }

    // Spec "Picking a day", the side panel's lists and filters.
    @Test
    fun pickingADayShowsItsEventsAndTasks() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        assertTrue(store.createItem(Item(title = "Pay rent", roles = Role.TASK, dueDate = 20270112)))
        assertTrue(store.createItem(Item(title = "Old bill", roles = Role.TASK, dueDate = 20270103)))
        assertTrue(store.createItem(Item(title = "Paid", roles = Role.TASK, dueDate = 20270102, done = true)))
        assertTrue(store.createItem(Item(title = "Later", roles = Role.TASK, dueDate = 20270113)))
        val ann = Item(title = "Ann Lee", roles = Role.CONTACT, firstName = "Ann", lastName = "Lee")
        assertTrue(store.createItem(ann))
        assertTrue(store.tagItem(ann.id, "Family"))
        assertTrue(store.createItem(Item(title = "Bo Day", roles = Role.CONTACT, firstName = "Bo", lastName = "Day")))
        calendar(model, CalendarView.Day)
        // Days with events are bold in the small months; the deleted 7th is not.
        assertTrue(20270105 in model.calendarMarks && 20270112 in model.calendarMarks && 20270202 in model.calendarMarks)
        assertFalse(20270107 in model.calendarMarks)
        // Today: the overdue task (not the done one) and nothing due today.
        assertEquals(listOf("Old bill"), model.sideRows.map { it.title })

        onNodeWithTag("side-month-0-2027-01-12").performClick()
        settle(model)
        assertEquals(CalendarView.Day, model.calendarView)
        onNodeWithTag("cal-title").assertTextEquals("Tue 12 January 2027")
        onNodeWithTag("entry-20270112-17:00 Training").performScrollTo().assertIsDisplayed()
        // Overdue first, then those due that day.
        assertEquals(listOf("Old bill", "Bins out", "Pay rent"), model.sideRows.map { it.title })
        onNodeWithTag("side-row-Old bill").assertIsDisplayed()
        // The next month's small month picks a day too.
        onNodeWithTag("side-month-1-2027-02-02").performClick()
        settle(model)
        assertEquals(20270202, model.calendarDate)
        onNodeWithTag("side-month-0-2027-01-12").assertDoesNotExist() // February and March now
        model.showCalendar(date = 20270112)
        settle(model)

        // A task's box ticks it off at once; a double click opens it in Tasks.
        press(model, "side-row-Old bill-check")
        assertTrue(store.itemsWithRole(Role.TASK).map { store.item(it)!! }.single { it.title == "Old bill" }.done)
        assertEquals(listOf("Bins out", "Pay rent"), model.sideRows.map { it.title })

        // Contacts: all, by Look up and category.
        press(model, "side-tab-1")
        assertEquals(listOf("Ann Lee", "Bo Day"), model.sideRows.map { it.title })
        type("side-lookup", "bo")
        settle(model)
        assertEquals(listOf("Bo Day"), model.sideRows.map { it.title })
        // Leaving the Calendar and coming back: the box and the list still agree.
        onNodeWithTag("section-Notes").performClick()
        settle(model)
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        onNodeWithTag("side-lookup").assertTextEquals("bo")
        assertEquals(listOf("Bo Day"), model.sideRows.map { it.title })
        type("side-lookup", "")
        settle(model)
        press(model, "side-category")
        press(model, "side-category-Family")
        assertEquals(listOf("Ann Lee"), model.sideRows.map { it.title })
        press(model, "side-category")
        press(model, "side-category-none")
        assertEquals(listOf("Bo Day"), model.sideRows.map { it.title })
        open(model, "side-row-Bo Day")
        assertEquals(Section.Contacts, model.section)
        assertEquals("Bo Day", model.selected!!.title)
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        press(model, "side-tab-0")
        press(model, "side-category")
        press(model, "side-category-all")
        open(model, "side-row-Pay rent")
        assertEquals(Section.Tasks, model.section)
        assertEquals("Pay rent", model.selected!!.title)
    }

    // Week, Month and Year: a click picks a day, a double click opens it in Day (spec "Year view").
    @Test
    fun weekAndYearViews() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model, CalendarView.Week)
        onNodeWithTag("cal-title").assertTextEquals("4 - 10 January 2027")
        assertEquals((20270104..20270110).toList(), model.calendarDays.map { it.date })
        onNodeWithTag("entry-20270105-18:00 Training").performScrollTo().assertIsDisplayed()
        press(model, "day-20270108")
        assertEquals(20270108, model.calendarDate)
        assertEquals(CalendarView.Week, model.calendarView)
        press(model, "cal-next")
        onNodeWithTag("cal-title").assertTextEquals("11 - 17 January 2027")
        open(model, "day-20270114")
        assertEquals(CalendarView.Day, model.calendarView)
        assertEquals(20270114, model.calendarDate)
        // An event's click in Week picks its day too.
        onNodeWithTag("cal-view-1").performClick()
        settle(model)
        onNodeWithTag("entry-20270112-17:00 Training").performScrollTo().performClick()
        settle(model)
        assertEquals(20270112, model.calendarDate)
        assertEquals(changed12th, model.selected!!.id)

        onNodeWithTag("cal-view-3").performClick()
        settle(model)
        onNodeWithTag("cal-title").assertTextEquals("2027")
        assertTrue(model.calendarDays.isEmpty()) // marks only
        assertTrue(20270105 in model.calendarMarks && 20271228 in model.calendarMarks)
        assertFalse(20270107 in model.calendarMarks)
        onNodeWithTag("year-3-2027-03-02").performClick()
        settle(model)
        assertEquals(20270302, model.calendarDate)
        assertEquals(CalendarView.Year, model.calendarView)
        open(model, "year-1-2027-01-19")
        assertEquals(CalendarView.Day, model.calendarView)
        onNodeWithTag("cal-title").assertTextEquals("Tue 19 January 2027")
        onNodeWithTag("entry-20270119-18:00 Training").performScrollTo().assertIsDisplayed()
        onNodeWithTag("cal-view-3").performClick()
        press(model, "cal-next")
        onNodeWithTag("cal-title").assertTextEquals("2028")
    }

    // Private items hidden by the PIN are left out of every view, the marks and the side list.
    @Test
    fun hiddenPrivateItemsAreInNoView() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        val secret = Item(title = "Secret", roles = Role.EVENT, isPrivate = true).also { startEvent(it, 20270115, 10 * 60) }
        assertTrue(store.createItem(secret))
        assertTrue(store.createItem(Item(title = "Hidden task", roles = Role.TASK, dueDate = 20270115, isPrivate = true)))
        assertTrue(store.createItem(Item(title = "Hidden friend", roles = Role.CONTACT, firstName = "Hidden", lastName = "friend", isPrivate = true)))
        calendar(model)
        // No PIN: shown, with the lock.
        assertTrue(entries(model, 20270115).single { it.item == secret.id }.locked)
        assertTrue(20270115 in model.calendarMarks)
        model.showCalendar(date = 20270115)
        settle(model)
        assertEquals(listOf("Hidden task"), model.sideRows.map { it.title }.filter { it == "Hidden task" })
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        settle(model)
        for (view in CalendarView.entries) {
            model.showCalendar(view = view)
            settle(model)
            assertTrue(model.calendarDays.flatMap { it.entries }.none { it.item == secret.id }, "$view")
            assertFalse(20270115 in model.calendarMarks, "$view")
        }
        assertTrue(model.sideRows.none { it.title == "Hidden task" })
        press(model, "side-tab-1")
        assertTrue(model.sideRows.none { it.title == "Hidden friend" })
        // Nor can the window open on it.
        model.openEventWindow(secret.id)
        settle(model)
        assertNull(model.eventWindow)
    }

    // Typing only the start date keeps the event's length, earlier or later (as moving it on the device).
    @Test
    fun changingOnlyTheStartDateKeepsTheLength() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        val swim = Item(title = "Swim", roles = Role.EVENT).also { startEvent(it, 20270120, 7 * 60) }
        val camp = Item(title = "Camp", roles = Role.EVENT, allDay = true, startDate = 20270120, endDate = 20270121)
        assertTrue(store.createItem(swim) && store.createItem(camp))
        calendar(model)
        for (to in listOf("2027-01-18", "2027-01-25")) {
            model.openEventWindow(swim.id)
            settle(model)
            type("event-date", to)
            onNodeWithTag("event-end-date").assertTextEquals(to)
            ok(model)
            assertEquals(parseDate(to), store.item(swim.id)!!.startDate)
            assertEquals(null, store.item(swim.id)!!.endDate)
        }
        model.openEventWindow(camp.id)
        settle(model)
        type("event-date", "2027-01-2") // half typed: the end waits
        type("event-date", "2027-01-22")
        onNodeWithTag("event-end-date").assertTextEquals("2027-01-23")
        ok(model)
        assertEquals(20270122, store.item(camp.id)!!.startDate)
        assertEquals(20270123, store.item(camp.id)!!.endDate)
        // A typed end date stays as typed.
        model.openEventWindow(camp.id)
        settle(model)
        type("event-end-date", "2027-01-26")
        type("event-date", "2027-01-24")
        onNodeWithTag("event-end-date").assertTextEquals("2027-01-26")
        ok(model)
        assertEquals(20270124, store.item(camp.id)!!.startDate)
        assertEquals(20270126, store.item(camp.id)!!.endDate)
    }

    // Opening a linked item from the window with changes typed asks first; links are saved only on OK.
    @Test
    fun openingALinkedItemAsksFirst() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        val kit = Item(title = "Kit list", roles = Role.NOTE)
        assertTrue(store.createItem(kit))
        assertTrue(store.attach(changed12th, kit.id))
        calendar(model)
        open(model, "entry-20270112-17:00 Training")
        press(model, "event-page-2")
        onNodeWithTag("linked-Kit list").assertIsDisplayed()
        press(model, "event-page-0")
        type("event-location", "Pool")
        press(model, "event-page-2")
        press(model, "linked-Kit list")
        onNodeWithTag("open-ask").assertIsDisplayed()
        press(model, "open-ask-keep")
        onNodeWithTag("event-window").assertIsDisplayed()
        assertEquals(Section.Calendar, model.section)
        press(model, "linked-Kit list")
        press(model, "open-ask-discard")
        assertNull(model.eventWindow)
        assertEquals(Section.Notes, model.section)
        assertEquals(kit.id, model.selected!!.id)
        assertEquals("", store.item(changed12th)!!.location)
        // Save: saved, then opened.
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        onNodeWithTag("cal-view-2").performClick()
        settle(model)
        open(model, "entry-20270112-17:00 Training")
        type("event-location", "Pool")
        press(model, "event-page-2")
        press(model, "linked-Kit list")
        press(model, "open-ask-save")
        assertNull(model.eventWindow)
        assertEquals("Pool", store.item(changed12th)!!.location)
        assertEquals(Section.Notes, model.section)
        assertEquals(kit.id, model.selected!!.id)
        // No changes: it opens straight away.
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        onNodeWithTag("cal-view-2").performClick()
        settle(model)
        open(model, "entry-20270112-17:00 Training")
        press(model, "event-page-2")
        press(model, "linked-Kit list")
        assertNull(model.eventWindow)
        assertEquals(kit.id, model.selected!!.id)
        // Save with a draft problem opens nothing, then or after the problem is fixed.
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        onNodeWithTag("cal-view-2").performClick()
        settle(model)
        open(model, "entry-20270112-17:00 Training")
        type("event-start", "late")
        press(model, "event-page-2")
        press(model, "linked-Kit list")
        press(model, "open-ask-save")
        onNodeWithTag("event-problem").assertTextEquals("Type the start as HH:MM")
        type("event-start", "17:15")
        ok(model)
        assertNull(model.eventWindow)
        assertEquals(17 * 60 + 15, store.item(changed12th)!!.startTime)
        assertEquals(Section.Calendar, model.section)
    }

    // A tag or link a sync already removed counts as removed; the rest of the save goes on.
    @Test
    fun removingWhatASyncAlreadyRemovedStillSaves() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        val kit = Item(title = "Kit list", roles = Role.NOTE)
        val rope = Item(title = "Rope", roles = Role.NOTE)
        assertTrue(store.createItem(kit))
        assertTrue(store.createItem(rope))
        assertTrue(store.attach(changed12th, kit.id))
        assertTrue(store.tagItem(changed12th, "Sport"))
        calendar(model)
        open(model, "entry-20270112-17:00 Training")
        type("event-location", "Pool")
        press(model, "tag-remove-Sport")
        press(model, "event-page-2")
        press(model, "link-remove-Kit list")
        press(model, "link-existing")
        press(model, "hit-Rope")
        model.awaitIdle()
        assertTrue(store.untagItem(changed12th, store.tagNamed("Sport")!!)) // the sync removed both first
        assertTrue(unlinkItems(store, changed12th, kit.id))
        ok(model)
        assertNull(model.eventWindow)
        assertNull(model.editError)
        assertEquals("Pool", store.item(changed12th)!!.location)
        assertTrue(store.tagsOf(changed12th).isEmpty())
        assertEquals(setOf(rope.id), attachedTo(store, changed12th))
    }

    // A refusal before anything is written keeps the window open, even after steps that needed no write.
    @Test
    fun aRefusalAfterStepsThatWroteNothingSavesNothing() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270112-17:00 Training")
        type("event-date", "2027-01-13")
        type("event-end", "17:30")
        // A sync moved it to the 13th too, starting later than the typed end.
        syncWrites(model, changed12th) { it.startDate = 20270113; it.startTime = 18 * 60; it.endTime = 19 * 60 }
        ok(model)
        assertEquals(19 * 60, store.item(changed12th)!!.endTime)
        assertEquals("Event not saved: the end must be after the start", model.editError)
        onNodeWithTag("event-problem").assertTextEquals("the end must be after the start")
        onNodeWithTag("event-window").assertIsDisplayed()
    }

    // While a save waits for a sync the window can't be cancelled; another window opened then keeps its own state.
    @Test
    fun aSaveWaitingForASyncKeepsItsWindow() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270112-17:00 Training")
        val (begin, end) = beginSession()
        begin()
        settle(model)
        type("event-location", "Pool")
        ok(model)
        onNodeWithTag("event-saving").assertIsDisplayed()
        onNodeWithTag("event-window-cancel").assertIsNotEnabled()
        onNodeWithTag("event-window-close").assertIsNotEnabled()
        model.openEventWindow(series, 20270114)
        settle(model)
        assertEquals(series, model.eventWindow!!.item.id)
        onNodeWithTag("event-saving").assertDoesNotExist()
        onNodeWithTag("event-window-ok").assertIsEnabled()
        onNodeWithTag("event-window-cancel").assertIsEnabled()
        model.awaitIdle()
        assertTrue(store.trashItem(changed12th)) // the session's merge deletes the first event: its save is refused
        end()
        model.reload()
        settle(model)
        assertEquals(series, model.eventWindow!!.item.id)
        onNodeWithTag("event-problem").assertDoesNotExist()
        onNodeWithTag("event-saving").assertDoesNotExist()
        assertTrue(model.editError!!.contains("deleted on another copy"))
        assertEquals("", store.item(changed12th)!!.location)
    }

    // All day unticked with no end shows the hour OK saves.
    @Test
    fun untickingAllDayShowsTheEndItGets() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        val trip = Item(title = "Trip", roles = Role.EVENT, startDate = 20270120, allDay = true)
        assertTrue(store.createItem(trip))
        calendar(model)
        model.openEventWindow(trip.id)
        settle(model)
        press(model, "event-allday")
        onNodeWithTag("event-start").assertTextEquals("09:00")
        onNodeWithTag("event-end").assertTextEquals("10:00")
        ok(model)
        val e = store.item(trip.id)!!
        assertEquals(listOf(false, 9 * 60, 10 * 60), listOf(e.allDay, e.startTime, e.endTime))
        // The end cleared in the window: saved with none, not the store's hour.
        val fair = Item(title = "Fair", roles = Role.EVENT, startDate = 20270121, allDay = true)
        assertTrue(store.createItem(fair))
        model.openEventWindow(fair.id)
        settle(model)
        press(model, "event-allday")
        type("event-end", "")
        ok(model)
        val f = store.item(fair.id)!!
        assertEquals(listOf(false, 9 * 60, null), listOf(f.allDay, f.startTime, f.endTime))
    }

    @Test
    fun aContactIsEditedAndItsBirthdayShowsInTheCalendar() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("new-item").performClick()
        settle(model)
        val id = model.selected!!.id
        onNodeWithTag("contact-FirstName").performTextReplacement("Ann")
        afterPause(model)
        assertEquals("Ann", store.item(id)!!.title)
        onNodeWithTag("contact-LastName").performTextReplacement("Lee")
        afterPause(model)
        assertEquals("Ann Lee", store.item(id)!!.title)
        onNodeWithTag("phone-new").performTextReplacement("0123 456")
        onNodeWithTag("phone-add").performClick()
        settle(model)
        assertEquals(listOf(LabelledText(3, "0123 456")), store.item(id)!!.phones) // Mobile first, as on the device
        onNodeWithTag("phone-label-0").performClick()
        settle(model)
        assertEquals(1, store.item(id)!!.phones[0].label) // then Work
        set(model, "birthday", "03-14")
        assertEquals(314, store.item(id)!!.birthday) // no year
        onNodeWithTag("contact-City").performTextReplacement("Leeds")
        afterPause(model)
        val back = openStore().item(id)!!
        assertEquals("Leeds", back.city)
        assertEquals(314, back.birthday)
        assertEquals("Ann Lee", back.title)

        // Every year in Events mode, under the contact's name (the Calendar opens in Day view).
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        model.showCalendar(date = 20270314)
        settle(model)
        assertEquals(listOf("Ann Lee's birthday"), entries(model, 20270314).map { it.text })
        // A double click opens the contact in Contacts (its edit window comes with redesign group 6).
        open(model, "entry-20270314-Ann Lee's birthday")
        assertEquals(Section.Contacts, model.section)
        onNodeWithTag("contact-City").assertTextEquals("Leeds")

        // A contact can't lose its name.
        onNodeWithTag("contact-FirstName").performTextReplacement("")
        afterPause(model)
        onNodeWithTag("contact-LastName").performTextReplacement("")
        afterPause(model)
        assertEquals("Lee", store.item(id)!!.title) // the last name alone still names it
        assertTrue(model.editError!!.contains("needs a name"))
        onNodeWithTag("contact-LastName-unsaved").assertIsDisplayed()
    }


    @Test
    fun aSyncedPhoneIsKeptWhileANameIsTyped() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model("basic")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("row-Sam Field").performClick()
        settle(model)
        val sam = model.selected!!.id
        val (begin, end) = beginSession()
        onNodeWithTag("contact-JobTitle").performTextReplacement("Surveyor")
        begin()
        syncWrites(model, sam) { it.phones.add(LabelledText(2, "01234 999")) }
        afterPause(model)
        end()
        model.reload()
        settle(model)
        val c = store.item(sam)!!
        assertEquals("Surveyor", c.jobTitle)
        assertEquals(listOf("+44 20 7946 0000", "01234 999"), c.phones.map { it.text })
        onNodeWithTag("phone-1").assertTextEquals("01234 999")

        // A phone changed by a sync under the user's typing isn't overwritten, and the typing isn't lost: both are kept.
        onNodeWithTag("phone-1").performTextReplacement("01234 000")
        syncWrites(model, sam) { it.phones[1] = LabelledText(2, "01234 888") }
        model.reload()
        settle(model)
        afterPause(model)
        assertEquals(listOf("+44 20 7946 0000", "01234 888", "01234 000"), store.item(sam)!!.phones.map { it.text })
        assertTrue(model.editNotice!!.contains("are both kept"))
        // The typed row stays the typed one; the sync's phone gets a row of its own.
        assertEquals(listOf("+44 20 7946 0000", "01234 888", "01234 000"), (0..2).map { textOf("phone-$it") })
    }

    private fun ComposeUiTest.textOf(tag: String): String =
        onNodeWithTag(tag).fetchSemanticsNode().config[SemanticsProperties.EditableText].text

    @Test
    fun removingAPhoneKeepsTheTypingInAnother() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model("basic")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("row-Sam Field").performClick()
        settle(model)
        val sam = model.selected!!.id
        syncWrites(model, sam) { it.phones.add(LabelledText(2, "01234 999")) }
        model.reload()
        settle(model)
        onNodeWithTag("phone-1").performTextReplacement("01234 555") // no pause: not saved yet
        model.removeLabelled(sam, false, "+44 20 7946 0000") // as × does, without taking the focus
        settle(model)
        assertEquals(listOf("01234 999"), store.item(sam)!!.phones.map { it.text })
        onNodeWithTag("phone-0").assertTextEquals("01234 555")
        afterPause(model)
        assertEquals(listOf("01234 555"), store.item(sam)!!.phones.map { it.text })
    }

    @Test
    fun aRefusedSaveStaysVisiblyUnsavedAndIsSentAgain() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("new-item").performClick()
        settle(model)
        val id = model.selected!!.id
        onNodeWithTag("contact-LastName").performTextReplacement("Lee")
        afterPause(model)
        onNodeWithTag("contact-LastName").performTextReplacement("")
        afterPause(model)
        // Refused (a contact needs a name): the field keeps what was typed, marked, and the store keeps the name.
        assertEquals("Lee", store.item(id)!!.lastName)
        onNodeWithTag("contact-LastName").assertTextEquals("")
        onNodeWithTag("contact-LastName-unsaved").assertIsDisplayed()
        // Another field's save doesn't clear the mark.
        onNodeWithTag("contact-City").performTextReplacement("York")
        afterPause(model)
        assertEquals("York", store.item(id)!!.city)
        onNodeWithTag("contact-LastName-unsaved").assertIsDisplayed()
        // Typed back to the stored text: nothing unsaved, so no mark.
        onNodeWithTag("contact-LastName").performTextReplacement("Lee")
        waitForIdle()
        onNodeWithTag("contact-LastName-unsaved").assertDoesNotExist()
        onNodeWithTag("contact-LastName").performTextReplacement("")
        afterPause(model)
        onNodeWithTag("contact-LastName-unsaved").assertIsDisplayed()
        // A first name makes the empty last name allowed; Enter sends it again.
        onNodeWithTag("contact-FirstName").performTextReplacement("Ann")
        afterPause(model)
        onNodeWithTag("contact-LastName").performClick()
        onNodeWithTag("contact-LastName").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        assertEquals("", store.item(id)!!.lastName)
        assertEquals("Ann", store.item(id)!!.title)
        onNodeWithTag("contact-LastName-unsaved").assertDoesNotExist()
    }

    @Test
    fun aRefusedTextIsNotSentAgainAsTheItemIsLeft() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        val other = Item(title = "Bo Day", roles = Role.CONTACT, firstName = "Bo", lastName = "Day")
        assertTrue(store.createItem(other))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("new-item").performClick()
        settle(model)
        onNodeWithTag("contact-LastName").performTextReplacement("Lee")
        afterPause(model)
        onNodeWithTag("contact-LastName").performTextReplacement("")
        afterPause(model)
        onNodeWithTag("contact-LastName-unsaved").assertIsDisplayed()
        onNodeWithTag("contact-City").performTextReplacement("York") // a success clears the window's error line
        afterPause(model)
        assertEquals(null, model.editError)
        onNodeWithTag("row-Bo Day").performClick()
        settle(model)
        // The refused text wasn't sent again on the way out, so no error shows against Bo.
        assertEquals(null, model.editError)
        assertEquals("Bo Day", model.selected!!.title)
    }

    @Test
    fun spacesAloneAreNothingToSave() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model("basic")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("row-Sam Field").performClick()
        settle(model)
        val sam = model.selected!!.id
        syncWrites(model, sam) { it.phones.add(LabelledText(2, "555")) }
        model.reload()
        settle(model)
        onNodeWithTag("phone-1").performTextReplacement("555 ")
        afterPause(model)
        onNodeWithTag("phone-1").performTextReplacement("555 1")
        afterPause(model)
        assertEquals(listOf("+44 20 7946 0000", "555 1"), store.item(sam)!!.phones.map { it.text })
        assertEquals(null, model.editNotice)
        // The same for a one-line field: a trailing space, then more.
        onNodeWithTag("contact-City").performTextReplacement("Hull ")
        afterPause(model)
        onNodeWithTag("contact-City").performTextReplacement("Hull 2")
        afterPause(model)
        assertEquals("Hull 2", store.item(sam)!!.city)
    }


    // The window saves only the fields typed in: a sync's change to another field is kept (design D10).
    @Test
    fun aSyncChangeToAnotherFieldKeepsBoth() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270112-17:00 Training") // the changed occurrence: a single event
        val (begin, end) = beginSession()
        begin()
        settle(model)
        type("event-location", "Pool")
        ok(model) // OK while a sync runs: the save waits for the session
        onNodeWithTag("event-saving").assertIsDisplayed()
        syncWrites(model, changed12th) { it.startTime = 16 * 60; it.endTime = 17 * 60 } // the session's merge
        assertEquals("", store.item(changed12th)!!.location)
        end()
        model.reload()
        settle(model)
        assertNull(model.eventWindow) // closed once saved
        val e = store.item(changed12th)!!
        assertEquals("Pool", e.location)
        assertEquals(16 * 60, e.startTime)

        // The window doesn't reload under the user; OK sends only what was typed.
        open(model, "entry-20270112-16:00 Training")
        onNodeWithTag("event-start").assertTextEquals("16:00")
        syncWrites(model, changed12th) { it.location = "Pool B" }
        model.reload()
        settle(model)
        onNodeWithTag("event-location").assertTextEquals("Pool")
        type("event-title", "Swim")
        ok(model)
        assertEquals("Pool B", store.item(changed12th)!!.location)
        assertEquals("Swim", store.item(changed12th)!!.title)

        // A note a sync changed while the window was open keeps the synced text; the typed one goes to a conflict note.
        open(model, "entry-20270112-16:00 Swim")
        press(model, "event-page-1")
        type("event-body", "Mine")
        syncWrites(model, changed12th) { it.body = "Theirs" }
        ok(model)
        assertEquals("Theirs", store.item(changed12th)!!.body)
        assertTrue(model.editNotice!!.contains("conflict note"))
        onNodeWithTag("edit-notice").assertIsDisplayed()
        assertTrue(store.itemsWithRole(Role.NOTE).any { store.item(it)!!.body.contains("Mine") })
    }

    @Test
    fun onlyTextForADateASyncRemovedIsKeptAsANote() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270119-18:00 Training")
        type("event-title", "Training (away)")
        assertTrue(store.deleteOccurrence(series, 20270119)) // a sync drops the date before the save
        ok(model, "scope-only")
        assertEquals("Training", store.item(series)!!.title)
        assertEquals(null, store.changedOccurrence(series, 20270119))
        val note = model.selected!!
        assertEquals("Training (away)", note.title)
        assertTrue(note.has(Role.NOTE))
        assertEquals(store.privateItem(store.item(series)!!), note.isPrivate)
        assertTrue(model.editNotice!!.contains("new note"))
    }

    // A field saved after a pause (the hosted Contacts editor's), typed back while a save is on its way.
    @Test
    fun typingBackWhileASaveIsOnItsWayIsSaved() = runSkikoComposeUiTest(size = WINDOW) {
        val lock = Any()
        val model = model("basic", lock = lock)
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("row-Sam Field").performClick()
        settle(model)
        val sam = model.selected!!.id
        val city = store.item(sam)!!.city
        // The store is busy (a sync holds the lock): saves wait on the worker, in order.
        val holding = java.util.concurrent.CountDownLatch(1)
        val release = java.util.concurrent.CountDownLatch(1)
        val holder = Thread {
            synchronized(lock) {
                holding.countDown()
                release.await()
            }
        }.apply { start() }
        holding.await()
        onNodeWithTag("contact-City").performTextReplacement("Hall")
        mainClock.advanceTimeBy(SAVE_DELAY_MS + 200) // "Hall" is sent
        waitForIdle()
        onNodeWithTag("contact-City").performTextReplacement(city)
        mainClock.advanceTimeBy(SAVE_DELAY_MS + 200) // back to the old text: sent too, counted from "Hall"
        waitForIdle()
        release.countDown()
        holder.join()
        settle(model)
        assertEquals(city, store.item(sam)!!.city)
        onNodeWithTag("contact-City").assertTextEquals(city)
    }

    @Test
    fun anEventWithAZoneIsShownInThePcsTime() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        // Weekly on Wednesdays, 23:30-23:45 in New York: 04:30-04:45 on Thursdays in London (UTC in January).
        val call = Item(
            title = "Call", roles = Role.EVENT, startDate = 20270120, startTime = 23 * 60 + 30, endTime = 23 * 60 + 45,
            timeZone = "America/New_York", repeatRule = "FREQ=WEEKLY",
        )
        assertTrue(store.createItem(call))
        calendar(model)
        assertTrue(entries(model, 20270120).none { it.item == call.id })
        val shown = entries(model, 20270121).single { it.item == call.id }
        assertEquals("04:30 Call", shown.text)
        assertEquals(20270120, shown.eventDate)
        // It opens on its own date, and edits stay in its own zone.
        open(model, "entry-20270121-04:30 Call")
        assertEquals(20270120, model.selectedOccurrence)
        onNodeWithTag("event-start").assertTextEquals("23:30")
        onNodeWithTag("event-date").assertTextEquals("2027-01-20")
        onNodeWithTag("event-zone").assertTextEquals("Times in America/New_York")
        press(model, "event-window-cancel")
        // The last day of the month view shows the call from the 2nd of February too (range widened).
        assertEquals(call.id, entries(model, 20270204).single { it.item == call.id }.item)

        // In New York's own zone it keeps its stored day and time.
        val there = calendarDays(store, 20270120, 20270120, CAL_TODAY, CalendarMode.Events, ZoneId.of("America/New_York")) { "" }
        assertEquals(23 * 60 + 30, there.single().entries.single { it.item == call.id }.startTime)
    }

    @Test
    fun theSameTextTwiceOnADayHasTwoTags() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        repeat(2) { assertTrue(store.createItem(Item(title = "Swim", roles = Role.EVENT, startDate = 20270120, startTime = 7 * 60))) }
        calendar(model)
        onNodeWithTag("entry-20270120-07:00 Swim").assertIsDisplayed()
        onNodeWithTag("entry-20270120-07:00 Swim#1").assertIsDisplayed()
        // Side by side in the Day view's hour grid.
        model.showCalendar(view = CalendarView.Day, date = 20270120)
        settle(model)
        onNodeWithTag("entry-20270120-07:00 Swim").performScrollTo().assertIsDisplayed()
        onNodeWithTag("entry-20270120-07:00 Swim#1").assertIsDisplayed()
        val a = onNodeWithTag("entry-20270120-07:00 Swim").fetchSemanticsNode().boundsInRoot
        val b = onNodeWithTag("entry-20270120-07:00 Swim#1").fetchSemanticsNode().boundsInRoot
        assertEquals(a.top, b.top)
        assertTrue(a.right <= b.left || b.right <= a.left)
    }
}
