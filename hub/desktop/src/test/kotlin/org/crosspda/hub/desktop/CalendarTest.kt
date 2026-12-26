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
import androidx.compose.ui.test.pressKey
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
 * Task 9.3 with the `repeats` fixture: Training every Tuesday and Thursday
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

    private fun ComposeUiTest.calendar(model: AppModel) {
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
    }

    private fun entries(model: AppModel, date: Int) = model.calendarDays.first { it.date == date }.entries

    private fun ComposeUiTest.set(model: AppModel, tag: String, text: String) {
        onNodeWithTag(tag).performTextReplacement(text)
        onNodeWithTag("$tag-set").performClick()
        settle(model)
    }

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
        calendar(model)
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

        // A day opens the Day list.
        onNodeWithTag("day-20270112").performClick()
        settle(model)
        onNodeWithTag("cal-title").assertTextEquals("Tue 12 January 2027")
        onNodeWithTag("entry-20270112-17:00 Training").assertIsDisplayed()
        onNodeWithTag("cal-next").performClick()
        settle(model)
        assertEquals(20270113, model.calendarDate)
        onNodeWithTag("cal-view-Month").performClick()
        onNodeWithTag("cal-next").performClick()
        settle(model)
        onNodeWithTag("cal-title").assertTextEquals("February 2027")
        assertEquals(series, entries(model, 20270202).single().item)

        // Tasks mode: the weekly task after its handled date, and no events.
        onNodeWithTag("cal-today").performClick()
        onNodeWithTag("cal-mode-Tasks").performClick()
        settle(model)
        assertEquals(listOf("Bins out"), entries(model, 20270112).map { it.text })
        assertTrue(entries(model, 20270105).isEmpty())
        assertTrue(entries(model, 20270114).isEmpty())
    }

    @Test
    fun oneOccurrenceOrTheWholeSeries() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("entry-20270119-18:00 Training").performClick()
        settle(model)
        assertEquals(20270119, model.selectedOccurrence)
        // Nothing can change until the user says which dates.
        onNodeWithTag("scope-only").assertIsDisplayed()
        assertEquals(false, model.selected!!.repeatRule.isEmpty())

        // Only this date: nothing is copied until a change is saved (as the device).
        onNodeWithTag("scope-only").performClick()
        settle(model)
        assertEquals(series, model.selected!!.id)
        assertEquals(series, store.eventOccurrences(20270119, 20270119).single().item)
        onNodeWithTag("scope-all").assertDoesNotExist() // the choice stays made
        set(model, "event-start", "07:00")
        // The first change made the date's copy, with the change, and opened it.
        val copy = model.selected!!
        assertNotEquals(series, copy.id)
        assertEquals(series, model.selectedSeriesOf)
        assertEquals(listOf(copy.id), store.eventOccurrences(20270119, 20270119).map { it.item })
        assertEquals(7 * 60, store.item(copy.id)!!.startTime)
        assertEquals(8 * 60, store.item(copy.id)!!.endTime) // the length kept
        assertEquals(18 * 60, store.item(series)!!.startTime)
        assertEquals(18 * 60, store.eventOccurrences(20270126, 20270126).single().startTime)

        // Typing for one date also goes to a copy, never the series.
        onNodeWithTag("entry-20270126-18:00 Training").performClick()
        settle(model)
        onNodeWithTag("scope-only").performClick()
        settle(model)
        onNodeWithTag("title").performTextReplacement("Training (away)")
        afterPause(model)
        assertEquals("Training", store.item(series)!!.title)
        val copy26 = store.changedOccurrence(series, 20270126)!!
        assertEquals("Training (away)", store.item(copy26)!!.title)
        assertEquals(copy26, model.selected!!.id)

        // All dates: the series itself.
        onNodeWithTag("entry-20270121-18:00 Training").performClick()
        settle(model)
        onNodeWithTag("scope-all").performClick()
        settle(model)
        onNodeWithTag("event-location").performTextReplacement("Gym")
        afterPause(model)
        assertEquals("Gym", store.item(series)!!.location)
        assertEquals("", store.item(copy.id)!!.location)
        assertEquals("Gym", openStore().item(series)!!.location)
    }

    @Test
    fun everyFieldIsReadOnlyUntilTheDatesAreChosen() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("entry-20270119-18:00 Training").performClick()
        settle(model)
        val readOnly = SemanticsMatcher.expectValue(SemanticsProperties.IsEditable, false)
        val editable = SemanticsMatcher.expectValue(SemanticsProperties.IsEditable, true)
        for (tag in listOf("title", "body", "event-date", "event-start", "event-end", "event-location", "tag-input")) {
            onNodeWithTag(tag).assert(readOnly)
        }
        onNodeWithTag("event-allday").assertIsNotEnabled()
        onNodeWithTag("repeat-Daily").assertIsNotEnabled()
        onNodeWithTag("scope-all").performClick()
        settle(model)
        for (tag in listOf("title", "body", "event-date", "event-start", "event-location")) onNodeWithTag(tag).assert(editable)
    }

    @Test
    fun movingTheSeriesMovesItsDays() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("entry-20270121-18:00 Training").performClick()
        settle(model)
        onNodeWithTag("scope-all").performClick()
        settle(model)
        // Thursday the 21st to Friday the 22nd: Tuesdays and Thursdays become Wednesdays and Fridays.
        set(model, "event-date", "2027-01-22")
        // The occurrence shown moved with it, so a second correction counts from the 22nd.
        assertEquals(20270122, model.selectedOccurrence)
        onNodeWithTag("event-date").assertTextEquals("2027-01-22")
        val s = store.item(series)!!
        assertEquals(20270106, s.startDate)
        assertEquals(listOf(20270108), s.excludedDates)
        // The changed occurrence keeps its own day and replaces the moved date (the 13th).
        assertEquals(
            listOf(20270106, 20270112, 20270115, 20270120, 20270122, 20270127, 20270129),
            store.eventOccurrences(20270101, 20270131).map { it.date },
        )
        assertEquals(changed12th, store.eventOccurrences(20270112, 20270112).single().item)
        set(model, "event-date", "2027-01-23") // Friday to Saturday: one more day
        assertEquals(20270107, store.item(series)!!.startDate)
        assertEquals(20270123, model.selectedOccurrence)
    }

    @Test
    fun aSeriesASyncMovedIsNotMovedFromAStaleDate() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("entry-20270121-18:00 Training").performClick()
        settle(model)
        onNodeWithTag("scope-all").performClick()
        settle(model)
        // A sync moves the series to Mondays and Wednesdays; the window still shows Thursday the 21st.
        model.awaitIdle()
        val moved = store.item(series)!!
        moved.repeatRule = "FREQ=WEEKLY;BYDAY=MO,WE"
        moved.startDate = 20270104
        moved.endDate = moved.endDate?.let { 20270104 }
        assertTrue(store.saveItem(moved))
        model.moveEvent(series, 20270121, 20270122)
        settle(model)
        assertEquals(20270104, store.item(series)!!.startDate)
        assertTrue(model.editError!!.contains("changed on another copy"))
    }

    @Test
    fun deletingOneDate() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("entry-20270114-18:00 Training").performClick()
        settle(model)
        // Below the fold since the frame (menus, toolbar, status bar) took some height.
        onNodeWithTag("delete-only").performScrollTo().performClick()
        settle(model)
        assertTrue(store.eventOccurrences(20270114, 20270114).isEmpty())
        assertEquals(1, store.eventOccurrences(20270121, 20270121).size)
        assertTrue(entries(model, 20270114).isEmpty())
        assertEquals(null, model.selected)
    }

    @Test
    fun aNewEventIsEditedAndRoundTrips() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("day-20270120").performClick()
        settle(model)
        onNodeWithTag("new-item").performClick()
        settle(model)
        val id = model.selected!!.id
        assertEquals(20270120, store.item(id)!!.startDate)
        assertEquals(9 * 60, store.item(id)!!.startTime)
        onNodeWithTag("title").performTextReplacement("Dentist")
        afterPause(model)
        set(model, "event-start", "10:30")
        set(model, "event-end", "11:15")
        onNodeWithTag("repeat-Monthly").performClick()
        settle(model)
        val back = openStore().item(id)!!
        assertEquals("Dentist", back.title)
        assertEquals(10 * 60 + 30, back.startTime)
        assertEquals(11 * 60 + 15, back.endTime)
        assertEquals("FREQ=MONTHLY", back.repeatRule)
        assertEquals(listOf("10:30 Dentist"), entries(model, 20270120).map { it.text }.filter { "Dentist" in it })
        // An end before the start is refused.
        set(model, "event-end", "09:00")
        assertEquals(11 * 60 + 15, store.item(id)!!.endTime)
        assertTrue(model.editError!!.contains("after the start"))
        // All day, then a start time again.
        onNodeWithTag("event-allday").performClick()
        settle(model)
        assertEquals(true, store.item(id)!!.allDay)
        assertEquals(null, store.item(id)!!.startTime)
        onNodeWithTag("event-allday").performClick()
        settle(model)
        assertEquals(9 * 60, store.item(id)!!.startTime)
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

        // Every year in Events mode, under the contact's name.
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        model.showCalendar(date = 20270314)
        settle(model)
        assertEquals(listOf("Ann Lee's birthday"), entries(model, 20270314).map { it.text })
        onNodeWithTag("entry-20270314-Ann Lee's birthday").performClick()
        settle(model)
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
    fun aSyncChangeToAnotherFieldKeepsBoth() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("entry-20270112-17:00 Training").performClick() // the changed occurrence: a single event
        settle(model)
        val (begin, end) = beginSession()
        onNodeWithTag("event-location").performTextReplacement("Pool")
        begin()
        syncWrites(model, changed12th) { it.startTime = 16 * 60; it.endTime = 17 * 60 } // the session's merge
        afterPause(model) // the location save is queued behind the session
        assertEquals("", store.item(changed12th)!!.location)
        end()
        model.reload()
        settle(model)
        val e = store.item(changed12th)!!
        assertEquals("Pool", e.location)
        assertEquals(16 * 60, e.startTime)
        onNodeWithTag("event-start").assertTextEquals("16:00")

        // A sync's change to a field not being edited shows up.
        syncWrites(model, changed12th) { it.location = "Pool B" }
        model.reload()
        settle(model)
        onNodeWithTag("event-location").assertTextEquals("Pool B")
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

    @Test
    fun onlyTextForADateASyncRemovedIsKeptAsANote() = runSkikoComposeUiTest(size = WINDOW) {
        val model = model()
        calendar(model)
        onNodeWithTag("entry-20270119-18:00 Training").performClick()
        settle(model)
        onNodeWithTag("scope-only").performClick()
        settle(model)
        onNodeWithTag("title").performTextReplacement("Training (away)")
        assertTrue(store.deleteOccurrence(series, 20270119)) // a sync drops the date before the save
        afterPause(model)
        assertEquals("Training", store.item(series)!!.title)
        assertEquals(null, store.changedOccurrence(series, 20270119))
        val note = model.selected!!
        assertEquals("Training (away)", note.title)
        assertTrue(note.has(Role.NOTE))
        assertEquals(store.privateItem(store.item(series)!!), note.isPrivate)
        assertTrue(model.editNotice!!.contains("new note"))
    }

    @Test
    fun typingBackWhileASaveIsOnItsWayIsSaved() = runSkikoComposeUiTest(size = WINDOW) {
        val lock = Any()
        val model = model(lock = lock)
        calendar(model)
        onNodeWithTag("entry-20270112-17:00 Training").performClick()
        settle(model)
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
        onNodeWithTag("event-location").performTextReplacement("Hall")
        mainClock.advanceTimeBy(SAVE_DELAY_MS + 200) // "Hall" is sent
        waitForIdle()
        onNodeWithTag("event-location").performTextReplacement("")
        mainClock.advanceTimeBy(SAVE_DELAY_MS + 200) // back to empty: sent too, counted from "Hall"
        waitForIdle()
        release.countDown()
        holder.join()
        settle(model)
        assertEquals("", store.item(changed12th)!!.location)
        onNodeWithTag("event-location").assertTextEquals("")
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
        onNodeWithTag("entry-20270121-04:30 Call").performClick()
        settle(model)
        assertEquals(20270120, model.selectedOccurrence)
        onNodeWithTag("event-start").assertTextEquals("23:30")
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
    }
}
