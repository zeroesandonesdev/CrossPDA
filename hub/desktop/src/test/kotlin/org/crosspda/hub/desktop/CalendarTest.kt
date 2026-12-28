package org.crosspda.hub.desktop

import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.requestFocus
import org.crosspda.hub.desktop.ui.skin.HubTheme
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.DIALOG_FILL_BODY
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.contrastRatio
import org.crosspda.hub.desktop.ui.components.messageFill
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.SkinStyle
import androidx.compose.ui.test.getBoundsInRoot
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.assertIsFocused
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

    /**
     * Closes every model first (its worker may still be writing a save the
     * window queued as it closed), then deletes the folders, each whatever
     * the others did. A file written during the delete makes the folder's
     * own delete fail, so it is tried again for up to 5 s.
     */
    @AfterTest
    fun cleanUp() {
        try {
            models.forEach(::closeModel)
        } finally {
            for (f in folders) deleteFolder(f)
        }
    }

    private fun deleteFolder(f: File) {
        val until = System.currentTimeMillis() + 5_000
        while (!f.deleteRecursively() && f.exists() && System.currentTimeMillis() < until) Thread.sleep(50)
        check(!f.exists()) { "test folder left behind: $f" }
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

    /** The Calendar, in Month view unless [view] says otherwise ([skin]: the user's skin, else the default). */
    private fun ComposeUiTest.calendar(model: AppModel, view: CalendarView = CalendarView.Month, skin: Skin? = null) {
        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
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

    /** [block] in the Classic and the Native style, each in its own test window. */
    private fun calStyles(size: Size = WINDOW, block: ComposeUiTest.(Skin) -> Unit) {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = size) { block(skin) }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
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
        // A draft in the task window, due that day; made by OK (review L8).
        assertEquals(20270120, model.itemWindow!!.item.dueDate)
        assertTrue(model.itemWindow!!.isNew)
        onNodeWithTag("task-title").performTextReplacement("Pick up seeds")
        press(model, "task-window-ok")
        val todo = store.item(model.selected!!.id)!!
        assertTrue(todo.has(Role.TASK))
        assertEquals("Pick up seeds", todo.title)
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
        press(model, "event-repeat")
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
        onNodeWithTag("tag-input").performKeyInput { pressKey(Key.Enter) }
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
    // 16.2 review: at the smallest window (960 x 600) no button label is cut in the Event, Task and Contact windows'
    // footers or in the repeating event's question bar, in Classic and Native.
    @Test
    fun noButtonLabelIsCutInTheItemWindows() = calStyles(Size(960f, 600f)) { skin ->
        val model = model()
        assertTrue(store.createItem(Item(title = "Old bill", roles = Role.TASK, dueDate = 20270103)))
        assertTrue(store.createItem(Item(title = "Bo Day", roles = Role.CONTACT, firstName = "Bo", lastName = "Day")))
        calendar(model, skin = skin)
        open(model, "entry-20270119-18:00 Training")
        onNodeWithTag("event-window").assertIsDisplayed()
        onNodeWithTag("delete-all").assertExists()
        assertEquals(emptyList(), cutButtonLabels(), "the repeating event's footer")
        type("event-start", "07:00")
        press(model, "event-window-ok")
        onNodeWithTag("scope-all").assertExists()
        assertEquals(emptyList(), cutButtonLabels(), "the repeating event's question bar")
        press(model, "scope-back")
        press(model, "event-window-cancel")
        onNodeWithTag("event-window").assertDoesNotExist()
        press(model, "side-tab-0")
        open(model, "side-row-Old bill")
        onNodeWithTag("task-window").assertIsDisplayed()
        onNodeWithTag("task-delete").assertExists()
        assertEquals(emptyList(), cutButtonLabels(), "the task's footer")
        press(model, "task-window-cancel")
        press(model, "side-tab-1")
        open(model, "side-row-Bo Day")
        onNodeWithTag("contact-window").assertIsDisplayed()
        assertEquals(emptyList(), cutButtonLabels(), "the contact's footer")
        press(model, "contact-window-cancel")
    }

    // 16.3: the side panel's category filter is a dropdown. Picking by click and by keys filters the side list, the
    // open list floats over it without moving it, and the Calendar's notice is a message bar whose OK dismisses it;
    // in Classic and Native.
    @Test
    fun theSideCategoryIsADropDownAndTheNoticeIsABar() = calStyles { skin ->
        val model = model()
        val ann = Item(title = "Ann Lee", roles = Role.CONTACT, firstName = "Ann", lastName = "Lee")
        assertTrue(store.createItem(ann))
        assertTrue(store.tagItem(ann.id, "Family"))
        assertTrue(store.createItem(Item(title = "Bo Day", roles = Role.CONTACT, firstName = "Bo", lastName = "Day")))
        calendar(model, skin = skin)
        press(model, "side-tab-1")
        assertEquals(listOf("Ann Lee", "Bo Day"), model.sideRows.map { it.title })
        assertDropDown("side-category", "All categories")
        val list = onNodeWithTag("side-list").getBoundsInRoot()
        onNodeWithTag("side-category").performClick()
        waitForIdle()
        onNodeWithTag("side-category-list").assertIsDisplayed()
        assertEquals(list, onNodeWithTag("side-list").getBoundsInRoot(), "the open list leaves the side list where it was")
        press(model, "side-category-Family")
        onNodeWithTag("side-category-list").assertDoesNotExist()
        assertEquals(listOf("Ann Lee"), model.sideRows.map { it.title })
        assertDropDown("side-category", "Family")
        // By keys: Enter opens the list, Home goes to All, Down to No category, Enter picks it.
        onNodeWithTag("side-category").requestFocus()
        onNodeWithTag("side-category").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        onNodeWithTag("side-category-list").performKeyInput { pressKey(Key.MoveHome); pressKey(Key.DirectionDown); pressKey(Key.Enter) }
        settle(model)
        assertEquals(CategoryFilter.None, model.sideCategory)
        assertEquals(listOf("Bo Day"), model.sideRows.map { it.title })

        // A notice: a note typed here while a sync changed it is kept in a conflict note.
        open(model, "entry-20270112-17:00 Training")
        press(model, "event-page-1")
        type("event-body", "Mine")
        syncWrites(model, changed12th) { it.body = "Theirs" }
        ok(model)
        onNodeWithTag("edit-notice-bar").assertIsDisplayed()
        onNodeWithTag("edit-notice").assertTextContains("conflict note", substring = true)
        press(model, "notice-ok")
        onNodeWithTag("edit-notice-bar").assertDoesNotExist()
        assertNull(model.editNotice)
    }

    // 16.5: the header as the mock-up, "Go to... Today ◀ <title> ▶" on the left and Events | Tasks on the right, the
    // arrows named for screen readers; Go to... opens a small month and a date box in a popup: a picked day or a typed
    // date shows that day, a bad date says why, Escape or a press outside closes it without moving; in Classic and
    // Native, at 960 x 600.
    @Test
    fun theHeaderAndGoToAsTheMockUp() = calStyles(Size(960f, 600f)) { skin ->
        val model = model()
        calendar(model, CalendarView.Day, skin = skin)
        val goto = onNodeWithTag("cal-goto").getBoundsInRoot()
        val today = onNodeWithTag("cal-today").getBoundsInRoot()
        val prev = onNodeWithTag("cal-prev").getBoundsInRoot()
        val title = onNodeWithTag("cal-title").getBoundsInRoot()
        val next = onNodeWithTag("cal-next").getBoundsInRoot()
        val mode = onNodeWithTag("cal-mode").getBoundsInRoot()
        assertTrue(goto.right <= today.left && today.right <= prev.left && prev.right <= title.left && title.right <= next.left && next.right < mode.left, "Go to, Today, ◀, the title, ▶, then the switch")
        assertTrue(mode.left - next.right > 40.dp, "Events | Tasks apart on the right")
        onNodeWithTag("cal-prev").assertContentDescriptionEquals("Previous day")
        onNodeWithTag("cal-next").assertContentDescriptionEquals("Next day")
        press(model, "cal-view-2")
        onNodeWithTag("cal-prev").assertContentDescriptionEquals("Previous month")
        press(model, "cal-view-0")

        // A day picked in the popup's month.
        press(model, "cal-goto")
        onNodeWithTag("cal-goto-popup").assertIsDisplayed()
        onNodeWithTag("cal-goto-date").assertIsFocused()
        press(model, "cal-goto-month-next")
        press(model, "cal-goto-month-prev")
        press(model, "cal-goto-month-2027-01-15")
        onNodeWithTag("cal-goto-popup").assertDoesNotExist()
        assertEquals(20270115, model.calendarDate)
        onNodeWithTag("cal-title").assertTextEquals(calendarTitle(CalendarView.Day, 20270115))
        // A typed date and Enter.
        press(model, "cal-goto")
        onNodeWithTag("cal-goto-date").performTextInput("2027-02-03")
        onNodeWithTag("cal-goto-date").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        onNodeWithTag("cal-goto-popup").assertDoesNotExist()
        assertEquals(20270203, model.calendarDate)
        // A bad date says why and stays; Escape closes without moving.
        press(model, "cal-goto")
        onNodeWithTag("cal-goto-date").performTextInput("3 Feb")
        onNodeWithTag("cal-goto-date").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        onNodeWithTag("cal-goto-problem").assertIsDisplayed()
        onNodeWithTag("cal-goto-popup").performKeyInput { pressKey(Key.Escape) }
        settle(model)
        onNodeWithTag("cal-goto-popup").assertDoesNotExist()
        assertEquals(20270203, model.calendarDate)
        assertEquals(CalendarView.Day, model.calendarView)
        onNodeWithTag("cal-goto").assertIsFocused()
        // A press outside the popup closes it without moving the date, and presses nothing under it (16.6).
        press(model, "cal-goto")
        press(model, "cal-goto-month-next")
        onNodeWithTag("cal-goto-popup-outside").performMouseInput { click(bottomRight - Offset(8f, 8f)) }
        settle(model)
        onNodeWithTag("cal-goto-popup").assertDoesNotExist()
        assertEquals(20270203, model.calendarDate)
        assertEquals(CalendarView.Day, model.calendarView)
        // The popup's date box and its month's arrows have a role and a name.
        press(model, "cal-goto")
        for (part in listOf("cal-goto-date", "cal-goto-month")) {
            val check = controlProblems(part)
            assertTrue(check.visited >= 1 && check.problems.isEmpty(), "$part: " + check.problems.joinToString())
        }
        onNodeWithTag("cal-goto-month-prev").assertContentDescriptionEquals("Previous month")
        onNodeWithTag("cal-goto-popup").performKeyInput { pressKey(Key.Escape) }
        settle(model)
    }

    // 16.7: the side panel as the mock-up at 960 x 600, in Classic and Native: 380 dp wide, the two small months side
    // by side, Tasks | Contacts with the category at its right, a table (done, P, Task, Due; Name, Primary) that sorts
    // on a header click (P, Task, Due), ticks and opens by mouse and keyboard, shows the missed date and a private
    // item's lock, Look up at the bottom filtering contacts; dragged to 320 dp the months stack; the day grid and its
    // header still fit.
    @Test
    fun theSidePanelAsTheMockUp() = calStyles(Size(960f, 600f)) { skin ->
        val model = model()
        assertTrue(store.createItem(Item(title = "Old bill", roles = Role.TASK, dueDate = 20270103, priority = 3)))
        assertTrue(store.createItem(Item(title = "Pay rent", roles = Role.TASK, dueDate = CAL_TODAY, priority = 5)))
        assertTrue(store.createItem(Item(title = "Zed", roles = Role.TASK, dueDate = CAL_TODAY, priority = 1, isPrivate = true)))
        val ann = Item(title = "Ann Lee", roles = Role.CONTACT, firstName = "Ann", lastName = "Lee").also { it.phones += LabelledText(3, "07700 900456") }
        assertTrue(store.createItem(ann))
        assertTrue(store.createItem(Item(title = "Bo Day", roles = Role.CONTACT, firstName = "Bo", lastName = "Day")))
        calendar(model, CalendarView.Day, skin = skin)
        val side = onNodeWithTag("calendar-side").getBoundsInRoot()
        assertEquals(380f, (side.right - side.left).value, 0.5f)
        // The months side by side.
        val m0 = onNodeWithTag("side-month-0").getBoundsInRoot()
        val m1 = onNodeWithTag("side-month-1").getBoundsInRoot()
        assertEquals(m0.top.value, m1.top.value, 0.5f)
        assertTrue(m1.left >= m0.right, "the next month beside the shown one")
        // Tasks | Contacts, the category at its right on the same row; Look up under the table.
        val tab = onNodeWithTag("side-tab").getBoundsInRoot()
        val cat = onNodeWithTag("side-category").getBoundsInRoot()
        assertTrue(cat.left > tab.right && cat.top < tab.bottom && tab.top < cat.bottom, "the category at the tab row's right: $tab $cat")
        assertTrue(onNodeWithTag("side-lookup").getBoundsInRoot().top >= onNodeWithTag("side-list").getBoundsInRoot().bottom, "Look up at the bottom")
        // The Tasks columns, and the listed order: overdue first, then by title.
        listOf("\u2713", "P", "Task", "Due").forEachIndexed { i, t -> onNodeWithTag("side-list-head-$i").assertTextContains(t) }
        fun order(vararg titles: String) {
            val tops = titles.map { onNodeWithTag("side-row-$it").getBoundsInRoot().top }
            assertEquals(tops.sorted(), tops, "the order ${titles.toList()}")
        }
        order("Old bill", "Pay rent", "Zed")
        // A header click sorts; again reverses.
        press(model, "side-list-head-1")
        order("Zed", "Old bill", "Pay rent")
        onNodeWithTag("side-list-sorted-1", useUnmergedTree = true).assertExists()
        press(model, "side-list-head-1")
        order("Pay rent", "Old bill", "Zed")
        press(model, "side-list-head-2")
        order("Old bill", "Pay rent", "Zed")
        // By Due: the overdue one first, and reversed last (ties in the listed order).
        press(model, "side-list-head-3")
        order("Old bill", "Pay rent", "Zed")
        press(model, "side-list-head-3")
        order("Pay rent", "Zed", "Old bill")
        // An overdue task's Due is the date it was missed; the others the shown day.
        onNodeWithText("3 Jan").assertIsDisplayed()
        assertEquals(2, onAllNodesWithText("5 Jan").fetchSemanticsNodes().size)
        // The lock on the private task only, named for screen readers.
        onNodeWithTag("side-row-Zed-lock", useUnmergedTree = true).assertContentDescriptionEquals("Private")
        onNodeWithTag("side-row-Pay rent-lock", useUnmergedTree = true).assertDoesNotExist()
        // The keyboard: Down selects the first row, Enter opens it.
        onNodeWithTag("side-list").requestFocus()
        onNodeWithTag("side-list").performKeyInput { pressKey(Key.DirectionDown) }
        settle(model)
        assertEquals("Pay rent", model.selected?.title)
        onNodeWithTag("side-list").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        onNodeWithTag("task-window").assertIsDisplayed()
        assertEquals("Pay rent", model.itemWindow!!.item.title)
        press(model, "task-window-cancel")
        // Ticking a task; a double click opens its window.
        press(model, "side-row-Zed-check")
        assertTrue(store.itemsWithRole(Role.TASK).map { store.item(it)!! }.single { it.title == "Zed" }.done)
        open(model, "side-row-Pay rent")
        onNodeWithTag("task-window").assertIsDisplayed()
        assertEquals("Pay rent", model.itemWindow!!.item.title)
        press(model, "task-window-cancel")
        // Contacts: Name and Primary; Look up filters them.
        press(model, "side-tab-1")
        listOf("Name", "Primary").forEachIndexed { i, t -> onNodeWithTag("side-list-head-$i").assertTextContains(t) }
        onNodeWithTag("side-row-Ann Lee").assertIsDisplayed()
        type("side-lookup", "bo")
        settle(model)
        onNodeWithTag("side-row-Bo Day").assertIsDisplayed()
        onNodeWithTag("side-row-Ann Lee").assertDoesNotExist()
        type("side-lookup", "")
        settle(model)
        val check = controlProblems("calendar-side")
        assertTrue(check.visited >= 4 && check.problems.isEmpty(), check.problems.joinToString())
        // The day grid and the header fit beside it.
        val grid = onNodeWithTag("hour-grid").getBoundsInRoot()
        assertTrue(grid.right <= side.left + 1.dp && grid.right - grid.left > 300.dp, "the day grid fits, $grid")
        assertTrue(onNodeWithTag("cal-mode").getBoundsInRoot().right <= side.left, "the header fits")
        assertEquals(emptyList(), cutButtonLabels())
        // Dragged to 320 dp: the months stack.
        onNodeWithTag("divider-calendar-side").performMouseInput {
            moveTo(center); press(); moveBy(Offset(30f * density, 0f)); moveBy(Offset(30f * density, 0f)); release()
        }
        settle(model)
        val narrow = onNodeWithTag("calendar-side").getBoundsInRoot()
        assertEquals(320f, (narrow.right - narrow.left).value, 0.5f)
        val s0 = onNodeWithTag("side-month-0").getBoundsInRoot()
        assertTrue(onNodeWithTag("side-month-1").getBoundsInRoot().top >= s0.bottom, "the months stacked")
        assertTrue(onNodeWithTag("side-lookup").getBoundsInRoot().bottom <= narrow.bottom, "Look up still shown")
    }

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
        // A double click opens the contact's or task's edit window over the Calendar (groups 5 and 6).
        open(model, "side-row-Bo Day")
        assertEquals(Section.Calendar, model.section)
        assertEquals("Bo Day", model.itemWindow!!.item.title)
        onNodeWithTag("contact-window").assertIsDisplayed()
        press(model, "contact-window-cancel")
        press(model, "side-tab-0")
        press(model, "side-category")
        press(model, "side-category-all")
        open(model, "side-row-Pay rent")
        assertEquals(Section.Calendar, model.section)
        assertEquals("Pay rent", model.itemWindow!!.item.title)
        onNodeWithTag("task-window").assertIsDisplayed()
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

    // 15.4: a bad end time typed, then Save from the Note tab: the Event tab comes back with the problem under End.
    @Test
    fun aProblemShowsItsTabAndField() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        pickDay(model, 20270120)
        press(model, "new-item")
        val id = model.eventWindow!!.item.id
        val end = store.item(id)!!.endTime
        type("event-end", "25:99")
        press(model, "event-page-1")
        press(model, "event-window-ok")
        onNodeWithTag("event-window").assertIsDisplayed()
        onNodeWithTag("event-page-0").assertIsSelected()
        onNodeWithTag("event-problem").assertTextEquals("Type the end as HH:MM")
        assertTrue(onNodeWithTag("event-problem").getBoundsInRoot().top >= onNodeWithTag("event-end").getBoundsInRoot().bottom)
        onNodeWithTag("event-end").assertIsFocused()
        assertEquals(end, store.item(id)!!.endTime)
        // A bad date is shown under the Starts row instead.
        type("event-end", "")
        type("event-date", "2027-02-30")
        press(model, "event-window-ok")
        onNodeWithTag("event-problem").assertTextEquals("Type the date as YYYY-MM-DD")
        assertTrue(onNodeWithTag("event-problem").getBoundsInRoot().bottom <= onNodeWithTag("event-end-date").getBoundsInRoot().top)
        onNodeWithTag("event-date").assertIsFocused()
        assertEquals(20270120, store.item(id)!!.startDate)
        // Save in the Save your changes? question: the problem's field keeps the focus, not the title.
        onNodeWithTag("event-title").performClick()
        settle(model)
        onNodeWithTag("event-title").assertIsFocused()
        onNodeWithTag("event-title").performKeyInput { pressKey(Key.Escape) }
        settle(model)
        onNodeWithTag("event-window-ask-save").assertIsDisplayed()
        press(model, "event-window-ask-save")
        settle(model)
        onNodeWithTag("event-window-ask-save").assertDoesNotExist()
        onNodeWithTag("event-problem").assertTextEquals("Type the date as YYYY-MM-DD")
        onNodeWithTag("event-date").assertIsFocused()
        assertEquals(20270120, store.item(id)!!.startDate)
    }

    // 15.5 review: Link, New in the event window is a menu of New note / New task / New event.
    @Test
    fun linkNewIsAMenuInTheEventWindow() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270112-17:00 Training")
        press(model, "event-page-2")
        onNodeWithTag("link-new-Note").assertDoesNotExist()
        press(model, "link-new")
        for (r in listOf("Note", "Task", "Event")) onNodeWithTag("link-new-$r").assertIsDisplayed()
        press(model, "link-new-Note")
        onNodeWithTag("link-new-list").assertDoesNotExist()
        onNodeWithTag("link-new-title").performTextReplacement("Pool kit")
        press(model, "link-new-ok")
        val kit = store.itemsWithRole(Role.NOTE).first { store.item(it)!!.title == "Pool kit" }
        assertTrue(store.linksOf(changed12th).any { it.other == kit })
    }

    // --- 15.7: the Event dialog on the new parts ---

    // The groups, All day hiding both time fields, and the end date following the start until it is typed.
    @Test
    fun theEventDialogsGroupsAllDayAndTheFollowingEnd() = calStyles { skin ->
        val model = model()
        calendar(model, skin = skin)
        open(model, "entry-20270112-17:00 Training")
        onNodeWithTag("event-window-type").assertTextEquals("Event")
        onNodeWithTag("event-title").assertTextEquals("Training")
        onNodeWithTag("event-title").assertIsFocused()
        for (g in listOf("event-when", "event-reminders", "event-where", "event-organise")) shown(g).assertIsDisplayed()
        shown("event-delete").assertIsDisplayed()
        onNodeWithTag("delete-only").assertDoesNotExist()
        onNodeWithTag("weekday-Tue").assertDoesNotExist() // not repeating: no weekday chips
        onNodeWithTag("event-repeat").assertTextEquals("None")
        // All day hides both times; off again, they come back.
        press(model, "event-allday")
        onNodeWithTag("event-start").assertDoesNotExist()
        onNodeWithTag("event-end").assertDoesNotExist()
        onNodeWithTag("event-date").assertIsDisplayed()
        onNodeWithTag("event-end-date").assertIsDisplayed()
        press(model, "event-allday")
        onNodeWithTag("event-start").assertTextEquals("17:00")
        onNodeWithTag("event-end").assertTextEquals("19:00")
        // The end date follows the start (keeping the length) until it is typed.
        type("event-date", "2027-01-13")
        onNodeWithTag("event-end-date").assertTextEquals("2027-01-13")
        onNodeWithTag("event-date-words").assertTextEquals("Wednesday 13 January")
        type("event-end-date", "2027-01-14")
        type("event-date", "2027-01-15")
        onNodeWithTag("event-end-date").assertTextEquals("2027-01-14")
        // A reminder chip: on shows a tick as well as the colour.
        press(model, "alarm-15")
        onNodeWithTag("alarm-15").assertIsSelected()
        onNode(hasText("\u2713") and hasAnyAncestor(hasTestTag("alarm-15")), useUnmergedTree = true).assertExists()
        onNode(hasText("\u2713") and hasAnyAncestor(hasTestTag("alarm-30")), useUnmergedTree = true).assertDoesNotExist()
        press(model, "event-window-cancel")
        assertEquals(20270112, store.item(changed12th)!!.startDate)
        assertTrue(store.item(changed12th)!!.alarms.isEmpty())
    }

    // A repeating date: the type line says so, the footer deletes this date or all, and Save asks in a bar with Save greyed.
    @Test
    fun aRepeatingDateAsksInTheBarAndSaveWaits() = calStyles { skin ->
        val model = model()
        calendar(model, skin = skin)
        open(model, "entry-20270119-18:00 Training")
        onNodeWithTag("event-window-type").assertTextEquals("Event \u00B7 repeats")
        shown("delete-only").assertIsDisplayed()
        shown("delete-all").assertIsDisplayed()
        onNodeWithTag("event-delete").assertDoesNotExist()
        // Tuesdays and Thursdays: Every week with both days ticked.
        onNodeWithTag("event-repeat").assertTextEquals("Every week")
        shown("weekday-Tue").assertIsSelected()
        shown("weekday-Thu").assertIsSelected()
        shown("weekday-Wed").assertIsNotSelected()
        type("event-location", "Gym")
        press(model, "event-window-ok")
        onNodeWithTag("scope-text-bar").assertIsDisplayed()
        onNodeWithTag("scope-text").assertTextEquals("This event repeats. Save the changes for:")
        onNodeWithTag("scope-only").assertTextEquals("Only Tue 19 Jan")
        onNodeWithTag("scope-why").assertDoesNotExist()
        onNodeWithTag("event-window-ok").assertIsNotEnabled()
        // The bar sits above the body, under the tabs.
        val bar = onNodeWithTag("scope-text-bar").getBoundsInRoot()
        assertTrue(bar.bottom <= onNodeWithTag("event-window-body").getBoundsInRoot().top)
        assertTrue(onNodeWithTag("event-page-0").getBoundsInRoot().bottom <= bar.top)
        assertEquals("", store.item(series)!!.location)
        press(model, "scope-only")
        onNodeWithTag("event-window").assertDoesNotExist()
        assertEquals("", store.item(series)!!.location)
        assertEquals("Gym", store.item(store.changedOccurrence(series, 20270119)!!)!!.location)
    }

    // Picking the repeat shown again changes nothing; On days, every 2 weeks and a rule made elsewhere are kept as they were.
    @Test
    fun theRepeatShownPickedAgainAndDeviceRulesAreKept() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        // On days (TU,TH) shows as Every week: picked again, nothing changes and Save just closes.
        open(model, "entry-20270119-18:00 Training")
        press(model, "event-repeat")
        press(model, "repeat-Weekly")
        onNodeWithTag("event-repeat-list").assertDoesNotExist()
        shown("weekday-Thu").assertIsSelected()
        press(model, "event-window-ok")
        onNodeWithTag("scope-text").assertDoesNotExist()
        onNodeWithTag("event-window").assertDoesNotExist()
        for ((rule, shownAs) in listOf("FREQ=WEEKLY;INTERVAL=2" to "Every 2 weeks", "FREQ=DAILY;INTERVAL=3" to "Other", "FREQ=WEEKLY;BYDAY=TU,TH" to "Every week")) {
            syncWrites(model, series) { it.repeatRule = rule }
            model.openEventWindow(series)
            settle(model)
            onNodeWithTag("event-repeat").assertTextEquals(shownAs)
            if (shownAs == "Other") onNodeWithTag("event-rule").assertTextEquals("Repeats: $rule (made elsewhere; pick a choice to replace it)")
            type("event-location", "Pitch $shownAs")
            press(model, "event-window-ok")
            onNodeWithTag("event-window").assertDoesNotExist()
            assertEquals(rule, store.item(series)!!.repeatRule, "for $shownAs")
            assertEquals("Pitch $shownAs", store.item(series)!!.location)
        }
    }

    // Text left in the "+ Tag" box counts as a change (Esc asks) and Save adds it.
    @Test
    fun aTypedTagCountsAndIsAddedBySave() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        open(model, "entry-20270112-17:00 Training")
        shown("tag-input").performClick()
        onNodeWithTag("tag-input").performTextInput("Sport")
        onNodeWithTag("event-title").performKeyInput { pressKey(Key.Escape) }
        settle(model)
        onNodeWithTag("event-window-ask-save").assertIsDisplayed()
        press(model, "event-window-ask-discard")
        onNodeWithTag("event-window").assertDoesNotExist()
        assertTrue(store.tagsOf(changed12th).isEmpty())
        open(model, "entry-20270112-17:00 Training")
        shown("tag-input").performClick()
        onNodeWithTag("tag-input").performTextInput("Sport")
        onNodeWithTag("event-window-ok").performClick()
        settle(model)
        onNodeWithTag("event-window").assertDoesNotExist()
        assertEquals(listOf("Sport"), store.tagsOf(changed12th).map { store.tag(it)!!.name })
    }

    // The tabs sit in the header's slot; the body is capped on a tall window, one height on every tab, and the note fills it.
    @Test
    fun theEventDialogsTabsAndCappedBody() = calStyles(Size(1100f, 1300f)) { skin ->
        val model = model()
        calendar(model, skin = skin)
        open(model, "entry-20270112-17:00 Training")
        fun bounds(tag: String) = onNodeWithTag(tag).getBoundsInRoot()
        fun height(tag: String) = bounds(tag).let { it.bottom - it.top }
        assertTrue(bounds("event-title").bottom <= bounds("event-page-0").top)
        assertTrue(bounds("event-page-0").bottom <= bounds("event-window-body").top)
        val eventTab = height("event-window-body")
        assertTrue(eventTab <= DIALOG_FILL_BODY.dp, "the body is $eventTab high")
        onNodeWithTag("event-page-1-badge", useUnmergedTree = true).assertDoesNotExist()
        press(model, "event-page-2")
        assertEquals(eventTab, height("event-window-body"))
        press(model, "event-page-1")
        assertEquals(eventTab, height("event-window-body"))
        assertTrue(height("event-body") > eventTab - 60.dp, "the note box is ${height("event-body")} of $eventTab")
        type("event-body", "Bring the cones.")
        onNodeWithTag("event-page-1-badge", useUnmergedTree = true).assertExists()
        // The footer stays inside the window.
        assertTrue(bounds("event-window-footer").bottom <= onRoot().getBoundsInRoot().bottom)
    }

    // 15.7 review: the question's short day is English, three letters each, whatever the computer's language.
    @Test
    fun theShortDayIsThreeLettersEach() {
        assertEquals("Tue 19 Jan", shortDay(20270119))
        assertEquals("Wed 1 Sep", shortDay(20270901))
    }

    // 15.7: the new text reads at 4.5:1: the question bar's note on its band, the zone and rule lines in a group, a ticked reminder.
    @Test
    fun theEventDialogsTextHasEnoughContrast() {
        val problems = mutableListOf<String>()
        for (skin in listOf(LightSkin, DarkSkin, NativeLightSkin, NativeDarkSkin)) {
            val c = skin.colors
            val group = if (skin.style == SkinStyle.Fluent) c.sidebar.compositeOver(c.background) else c.background
            val pairs = mapOf(
                "question bar text and note" to contrastRatio(c.text, messageFill(MessageKind.Question, c)),
                "zone and rule lines in a group" to contrastRatio(c.secondary, group),
            )
            for ((what, r) in pairs) if (r < 4.5) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // 15.11 review: every control in the Event dialog, on every tab, has a role (or is a text box) and a name.
    @Test
    fun everyControlInTheEventDialogHasARoleAndAName() = calStyles { skin ->
        val model = model()
        val swim = Item(title = "Swim", roles = Role.EVENT, body = "Bring goggles.").also { startEvent(it, 20270120, 7 * 60) }
        assertTrue(store.createItem(swim))
        assertTrue(store.tagItem(swim.id, "Sport"))
        calendar(model, skin = skin)
        model.openEventWindow(swim.id)
        settle(model)
        val problems = mutableListOf<String>()
        val least = listOf(20, 7, 7)
        for (page in 0..2) {
            press(model, "event-page-$page")
            val check = controlProblems("event-window")
            assertTrue(check.visited >= least[page], "tab $page: only ${check.visited} controls seen")
            problems += check.problems.map { "tab $page: $it" }
        }
        assertTrue(problems.isEmpty(), problems.distinct().joinToString("\n"))
    }
}
