package org.crosspda.hub.desktop

import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.graphics.toPixelMap
import org.crosspda.hub.desktop.ui.components.accentFillFor
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.requestFocus
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.getBoundsInRoot
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.withKeyDown
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.skin.HubTheme
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.DIALOG_FILL_BODY
import org.crosspda.hub.desktop.ui.components.contrastRatio
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.SkinStyle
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
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.HubSession
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.pair
import org.crosspda.hub.sync.runSession
import org.crosspda.hub.sync.HubSync
import java.io.File
import java.nio.file.Files
import java.util.concurrent.CountDownLatch
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

private val CON_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

private object ConClock : WallClock {
    override fun nowMs() = 1_798_804_800_000
}

private const val CON_TODAY = 20270105

/** The app window's size (Main.kt: 1100 x 720 dp, at density 1 here). */
private val C_WINDOW = Size(1100f, 720f)

/**
 * The Contacts table and the contact edit window (redesign group 6, design
 * D8 and D10). The window tests moved here from CalendarTest, where they
 * drove the hosted Contacts editor.
 */
@OptIn(ExperimentalTestApi::class)
class ContactsTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private lateinit var dir: File
    private lateinit var store: PimStore
    private lateinit var sync: HubSync

    /** As CalendarTest: every model closed first, then each folder deleted whatever the others did. */
    @AfterTest
    fun cleanUp() {
        try {
            models.forEach(::closeModel)
        } finally {
            deleteFolders(folders)
        }
    }

    private fun openStore(): PimStore = PimStore(JvmFiles(), ConClock, SecureRandomSource, dir.path).also {
        assertNotEquals(Log.OpenStatus.Failed, it.open().log.status)
    }

    private fun model(fixture: String = "basic", lock: Any = Any()): AppModel {
        dir = Files.createTempDirectory("hub-con").toFile().also { folders += it }
        CON_FIXTURES.resolve("logs/$fixture.log").copyTo(File(dir, "records-1.log"))
        store = openStore()
        val peers = SyncFile(JvmFiles(), dir.path, store.clock) { store.copyId }
        assertTrue(peers.open())
        sync = HubSync(store, peers) { CON_TODAY }
        return AppModel(store, lock, sync, today = { CON_TODAY }, nowMs = { ConClock.nowMs() }).also { models += it }
    }

    private fun contact(first: String, last: String, phone: String = "", category: String = ""): RecordId {
        val c = Item(roles = Role.CONTACT, firstName = first, lastName = last)
        c.title = contactTitle(c)
        if (phone.isNotEmpty()) c.phones += LabelledText(3, phone)
        assertTrue(store.createItem(c))
        if (category.isNotEmpty()) assertTrue(store.tagItem(c.id, category))
        return c.id
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        model.awaitIdle()
        waitForIdle()
        model.awaitIdle()
        waitForIdle()
    }

    private fun ComposeUiTest.contacts(model: AppModel, skin: Skin? = null) {
        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
    }

    /** Into view first: the window's page scrolls. */
    private fun ComposeUiTest.shown(tag: String) = onNodeWithTag(tag).also { n -> runCatching { n.performScrollTo() } }

    private fun ComposeUiTest.type(tag: String, text: String) {
        shown(tag).performTextReplacement(text)
        waitForIdle()
    }

    private fun ComposeUiTest.press(model: AppModel, tag: String) {
        shown(tag).performClick()
        settle(model)
    }

    /** Double-clicks a contact's row: its window opens. */
    private fun ComposeUiTest.openRow(model: AppModel, name: String) {
        onNodeWithTag("row-$name").performMouseInput { doubleClick() }
        settle(model)
        onNodeWithTag("contact-window").assertIsDisplayed()
    }

    private fun ComposeUiTest.ok(model: AppModel) = press(model, "contact-window-ok")

    /** [block] in the Classic and the Native style, each in its own test window. */
    private fun contactStyles(size: Size = C_WINDOW, block: ComposeUiTest.(Skin) -> Unit) {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = size) { block(skin) }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    /** A contact with three phones (Mobile, Work, Home) and two emails (Work, Home). */
    private fun manyWays(): RecordId {
        val c = Item(roles = Role.CONTACT, firstName = "Priya", lastName = "Shah", company = "Riverside Juniors FC", jobTitle = "Club secretary")
        c.title = contactTitle(c)
        c.phones += LabelledText(3, "07700 900456")
        c.phones += LabelledText(1, "01632 960321")
        c.phones += LabelledText(2, "01632 960987")
        c.emails += LabelledText(1, "priya@riverside.example")
        c.emails += LabelledText(2, "priya.shah@example.com")
        assertTrue(store.createItem(c))
        return c.id
    }

    private fun ComposeUiTest.textOf(tag: String): String =
        onNodeWithTag(tag).fetchSemanticsNode().config[SemanticsProperties.EditableText].text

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

    // Moved from CalendarTest (it typed into the hosted editor, a field saved after a pause).
    @Test
    fun aContactIsEditedAndItsBirthdayShowsInTheCalendar() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        press(model, "contact-new-item")
        onNodeWithTag("contact-window").assertIsDisplayed()
        val contacts = store.itemsWithRole(Role.CONTACT).size
        type("contact-FirstName", "Ann")
        type("contact-LastName", "Lee")
        press(model, "phone-add")
        type("phone-0", "0123 456")
        press(model, "phone-label-0") // Mobile first, as on the device; Work picked from the list
        press(model, "phone-label-0-Work phone")
        press(model, "contact-page-2")
        type("birthday", "03-14")
        press(model, "contact-page-1")
        type("contact-City", "Leeds")
        assertEquals(contacts, store.itemsWithRole(Role.CONTACT).size) // nothing is saved before OK (a draft)
        ok(model)
        assertNull(model.itemWindow)
        val id = store.itemsWithRole(Role.CONTACT).single { store.item(it)!!.title == "Ann Lee" }
        val back = openStore().item(id)!!
        assertEquals("Ann Lee", back.title)
        assertEquals(listOf(LabelledText(1, "0123 456")), back.phones)
        assertEquals(314, back.birthday) // no year
        assertEquals("Leeds", back.city)
        onNodeWithTag("row-Ann Lee").assertIsDisplayed()

        // Every year in Events mode, under the contact's name; a double click opens its window over the Calendar.
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        model.showCalendar(date = 20270314)
        settle(model)
        assertEquals(listOf("Ann Lee's birthday"), model.calendarDays.first { it.date == 20270314 }.entries.map { it.text })
        onNodeWithTag("entry-20270314-Ann Lee's birthday").performMouseInput { doubleClick() }
        settle(model)
        assertEquals(Section.Calendar, model.section)
        press(model, "contact-page-1")
        onNodeWithTag("contact-City").assertTextEquals("Leeds")
        press(model, "contact-page-0")

        // A contact can't lose its name: OK is refused and nothing is written.
        type("contact-FirstName", "")
        type("contact-LastName", "")
        ok(model)
        onNodeWithTag("contact-problem").assertTextEquals("A contact needs a name")
        assertEquals("Ann Lee", store.item(id)!!.title)
        type("contact-LastName", "Lee") // the last name alone still names it
        type("contact-FirstName", "")
        ok(model)
        assertEquals("Lee", store.item(id)!!.title)
    }

    // Spec "A sync changes the contact while its window is open"; moved from CalendarTest aSyncedPhoneIsKeptWhileANameIsTyped.
    @Test
    fun aSyncChangesTheContactWhileItsWindowIsOpen() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        openRow(model, "Sam Field")
        val sam = model.itemWindow!!.item.id
        val (begin, end) = beginSession()
        type("contact-JobTitle", "Surveyor")
        begin()
        syncWrites(model, sam) { it.phones.add(LabelledText(2, "01234 999")); it.company = "Acme Surveys" }
        ok(model) // OK while a sync runs: the save waits for the session
        onNodeWithTag("contact-saving").assertIsDisplayed()
        onNodeWithTag("contact-window-cancel").assertIsNotEnabled()
        end()
        model.reload()
        settle(model)
        assertNull(model.itemWindow)
        val c = store.item(sam)!!
        assertEquals("Surveyor", c.jobTitle)
        assertEquals("Acme Surveys", c.company) // the synced company stays beside the typed job title
        assertEquals(listOf("+44 20 7946 0000", "01234 999"), c.phones.map { it.text }) // the sync's phone stays
        openRow(model, "Sam Field")
        assertEquals("01234 999", textOf("phone-1"))

        // A phone changed by a sync under the user's typing isn't overwritten, and the typing isn't lost: both are kept.
        type("phone-1", "01234 000")
        syncWrites(model, sam) { it.phones[1] = LabelledText(2, "01234 888") }
        model.reload()
        settle(model)
        assertEquals("01234 000", textOf("phone-1")) // the window doesn't reload under the user
        ok(model)
        assertEquals(listOf("+44 20 7946 0000", "01234 888", "01234 000"), store.item(sam)!!.phones.map { it.text })
        assertTrue(model.editNotice!!.contains("are both kept"))
    }

    // Review L4: the name is checked against the contact as the store has it, before anything is written.
    @Test
    fun aNameASyncClearedIsRefusedBeforeAnyWrite() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        openRow(model, "Sam Field")
        val sam = model.itemWindow!!.item.id
        type("contact-FirstName", "")
        press(model, "contact-page-1")
        type("contact-City", "York")
        syncWrites(model, sam) { it.lastName = ""; it.company = "" }
        val count = store.log.slots.size
        ok(model)
        onNodeWithTag("contact-problem").assertIsDisplayed()
        assertTrue(model.windowSaveProblem!!.contains("needs a name"), model.windowSaveProblem)
        assertEquals(count, store.log.slots.size)
        // New contact: a draft, Cancel leaves nothing (review L8).
        press(model, "contact-window-cancel")
        val contacts = store.itemsWithRole(Role.CONTACT).size
        press(model, "contact-new-item")
        onNodeWithTag("contact-window").assertIsDisplayed()
        press(model, "contact-window-cancel")
        assertEquals(contacts, store.itemsWithRole(Role.CONTACT).size)
    }

    // Review M1: rows are matched as the device's sameEntry (label and text), so equal numbers stay apart.
    @Test
    fun aDuplicateNumberIsChangedOnlyInItsOwnRow() {
        val mobile = LabelledText(3, "0770")
        val work = LabelledText(1, "0770")
        val base = listOf(ContactEntry(0, 3, "0770", mobile), ContactEntry(1, 1, "0770", work))
        fun merged(rows: List<ContactEntry>): List<LabelledText> = mutableListOf(mobile, work).also { mergeEntries(it, base, rows) }
        // Remove Work: Mobile stays.
        assertEquals(listOf(mobile), merged(base.take(1)))
        // Relabel Work as Home: only that row changes.
        assertEquals(listOf(mobile, LabelledText(2, "0770")), merged(listOf(base[0], base[1].copy(label = 2))))
        // Retype Work: only that row changes.
        assertEquals(listOf(mobile, LabelledText(1, "0771")), merged(listOf(base[0], base[1].copy(text = "0771"))))
        // Retype Mobile with the entries stored the other way round: still its own entry.
        val swapped = mutableListOf(work, mobile)
        val r = mergeEntries(swapped, base, listOf(base[0].copy(text = "0779"), base[1]))
        assertEquals(listOf(work, LabelledText(3, "0779")), swapped)
        assertFalse(r.keptBoth)
        // A label changed on an entry a sync changed meanwhile: the sync's and the typed one are both kept.
        val synced = mutableListOf(mobile, LabelledText(1, "0999"))
        assertTrue(mergeEntries(synced, base, listOf(base[0], base[1].copy(label = 2))).keptBoth)
        assertEquals(listOf(mobile, LabelledText(1, "0999"), LabelledText(2, "0770")), synced)
    }

    // Review M1 through the window: Mobile and Work both 0770; each change touches only the Work row.
    @Test
    fun aDuplicateNumberInTheWindow() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        val id = contact("Dee", "Dupe", "0770")
        syncWrites(model, id) { it.phones.add(LabelledText(1, "0770")) }
        contacts(model)
        openRow(model, "Dee Dupe")
        press(model, "phone-label-1") // Work -> Home
        press(model, "phone-label-1-Home phone")
        ok(model)
        assertEquals(listOf(LabelledText(3, "0770"), LabelledText(2, "0770")), store.item(id)!!.phones)
        openRow(model, "Dee Dupe")
        type("phone-1", "0771")
        ok(model)
        assertEquals(listOf(LabelledText(3, "0770"), LabelledText(2, "0771")), store.item(id)!!.phones)
        syncWrites(model, id) { it.phones[1] = LabelledText(1, "0770") }
        model.reload()
        settle(model)
        openRow(model, "Dee Dupe")
        press(model, "phone-remove-1")
        ok(model)
        assertEquals(listOf(LabelledText(3, "0770")), store.item(id)!!.phones)
    }

    // Moved from CalendarTest.
    @Test
    fun removingAPhoneKeepsTheTypingInAnother() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        onNodeWithTag("row-Sam Field").performClick()
        settle(model)
        val sam = model.selected!!.id
        syncWrites(model, sam) { it.phones.add(LabelledText(2, "01234 999")) }
        model.reload()
        settle(model)
        openRow(model, "Sam Field")
        type("phone-1", "01234 555")
        press(model, "phone-remove-0")
        assertEquals("01234 555", textOf("phone-0"))
        assertEquals(2, store.item(sam)!!.phones.size) // nothing before OK
        ok(model)
        assertEquals(listOf("01234 555"), store.item(sam)!!.phones.map { it.text })
    }

    // Spec "Cancel keeps the item unchanged"; replaces CalendarTest aRefusedSaveStaysVisiblyUnsavedAndIsSentAgain
    // and aRefusedTextIsNotSentAgainAsTheItemIsLeft (a refused save now keeps the window open with its text).
    @Test
    fun aRefusedSaveKeepsTheTypingAndCancelKeepsTheContactUnchanged() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        openRow(model, "Sam Field")
        val sam = model.itemWindow!!.item.id
        val before = store.item(sam)!!
        type("contact-FirstName", "")
        type("contact-LastName", "")
        type("phone-0", "0161 000")
        press(model, "contact-page-1")
        type("contact-City", "York") // spec "Cancel keeps the item unchanged": a changed phone number
        ok(model)
        // Refused before anything is written: the window keeps what was typed.
        onNodeWithTag("contact-problem").assertIsDisplayed()
        onNodeWithTag("contact-window").assertIsDisplayed()
        assertEquals("", textOf("contact-LastName"))
        assertEquals(before.city, store.item(sam)!!.city)
        // Cancel drops it all, and nothing is sent later.
        press(model, "contact-window-cancel")
        onNodeWithTag("contact-window").assertDoesNotExist()
        settle(model)
        val after = store.item(sam)!!
        assertEquals(before.title, after.title)
        assertEquals(before.city, after.city)
        assertEquals(before.phones, after.phones)
        assertEquals(null, model.editError)
        // Typed back to the old text: OK has nothing to save.
        openRow(model, "Sam Field")
        val count = store.log.slots.size
        press(model, "contact-page-1")
        type("contact-City", "York")
        type("contact-City", before.city)
        ok(model)
        assertEquals(count, store.log.slots.size)
    }

    // Moved from CalendarTest.
    @Test
    fun spacesAloneAreNothingToSave() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        onNodeWithTag("row-Sam Field").performClick()
        settle(model)
        val sam = model.selected!!.id
        syncWrites(model, sam) { it.phones.add(LabelledText(2, "555")) }
        model.reload()
        settle(model)
        openRow(model, "Sam Field")
        val count = store.log.slots.size
        type("phone-1", "555 ")
        press(model, "contact-page-1")
        type("contact-City", store.item(sam)!!.city + " ")
        ok(model)
        assertEquals(count, store.log.slots.size)
        assertEquals(null, model.editNotice)
        openRow(model, "Sam Field")
        type("phone-1", "555 1")
        press(model, "contact-page-1")
        type("contact-City", "Hull 2 ")
        ok(model)
        assertEquals(listOf("+44 20 7946 0000", "555 1"), store.item(sam)!!.phones.map { it.text })
        assertEquals("Hull 2", store.item(sam)!!.city)
        assertEquals(null, model.editNotice)
    }

    // Replaces CalendarTest typingBackWhileASaveIsOnItsWayIsSaved: OK while the store is busy waits, then saves.
    @Test
    fun aSaveWhileTheStoreIsBusyLandsAndTheWindowWaits() = runSkikoComposeUiTest(size = C_WINDOW) {
        val lock = Any()
        val model = model(lock = lock)
        contacts(model)
        openRow(model, "Sam Field")
        val sam = model.itemWindow!!.item.id
        val holding = CountDownLatch(1)
        val release = CountDownLatch(1)
        val holder = Thread {
            synchronized(lock) {
                holding.countDown()
                release.await()
            }
        }.apply { start() }
        press(model, "contact-page-1")
        holding.await()
        type("contact-City", "Hall")
        shown("contact-window-ok").performClick()
        waitForIdle()
        onNodeWithTag("contact-saving").assertIsDisplayed()
        onNodeWithTag("contact-window-cancel").assertIsNotEnabled()
        release.countDown()
        holder.join()
        settle(model)
        assertEquals("Hall", store.item(sam)!!.city)
        onNodeWithTag("contact-window").assertDoesNotExist()
    }

    // Spec "Making a phone primary": the radio moves the row to the top, which the device shows first.
    @Test
    fun makingAPhonePrimary() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        openRow(model, "Sam Field")
        val sam = model.itemWindow!!.item.id
        press(model, "phone-add")
        type("phone-1", "07700 900123")
        press(model, "phone-primary-1")
        assertEquals("07700 900123", textOf("phone-0"))
        ok(model)
        assertEquals(listOf("07700 900123", "+44 20 7946 0000"), openStore().item(sam)!!.phones.map { it.text })
        onNodeWithTag("contacts-row-$sam").assertIsDisplayed()
        assertTrue(model.contactLines.first { it.id == sam }.primary.contains("07700 900123"))
    }

    // Spec "Making a phone primary", with the copies synced: the device lists Mobile first.
    @Test
    fun aPrimaryPhoneReachesTheDevice() = runSkikoComposeUiTest(size = C_WINDOW) {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        val pat = Item(roles = Role.CONTACT, firstName = "Pat", lastName = "Stone")
        pat.title = contactTitle(pat)
        pat.phones += LabelledText(1, "0113 111") // Work
        pat.phones += LabelledText(3, "07700 222") // Mobile
        assertTrue(dev.store.createItem(pat))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        hub.clock.now += 60_000
        dev.clock.now += 60_000
        store = hub.store
        val model = AppModel(hub.store, Any(), hub.sync, today = { CON_TODAY }, nowMs = { hub.clock.now }).also { models += it }
        contacts(model)
        assertTrue(model.contactLines.single { it.id == pat.id }.primary.startsWith("0113 111"))
        openRow(model, "Pat Stone")
        press(model, "phone-primary-1")
        ok(model)
        assertTrue(model.contactLines.single { it.id == pat.id }.primary.startsWith("07700 222"), model.contactLines.toString())
        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertEquals(listOf(3, 1), dev.store.item(pat.id)!!.phones.map { it.label })
    }

    // Spec "Jumping with the alphabet strip" and "Strip while sorted by category"; header sort both ways.
    @Test
    fun headerSortAndTheAlphabetStrip() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        val ann = contact("Ann", "Lee", "111", "Work")
        val bo = contact("Bo", "Day", "222", "Home")
        val cy = contact("Cy", "Moss", "", "Work")
        val zed = contact("Zed", "Moss")
        repeat(40) { contact("Filler", "Abbot %02d".format(it)) }
        val sue = contact("Sue", "Stone")
        contacts(model)
        // By last name, empty letters greyed.
        val mine = setOf(ann, bo, cy, zed)
        assertEquals(listOf(bo, ann, cy, zed), sortContacts(model.contactLines, SortState(CONTACT_NAME_COLUMN)).map { it.id }.filter { it in mine })
        onNodeWithTag("contacts-sorted-0", useUnmergedTree = true).assertIsDisplayed()
        onNodeWithTag("alpha-B").assertIsNotEnabled()
        // Category, then again the other way.
        onNodeWithTag("contacts-head-2", useUnmergedTree = true).performClick()
        settle(model)
        onNodeWithTag("contacts-sorted-2", useUnmergedTree = true).assertIsDisplayed()
        onNodeWithTag("contacts-head-2", useUnmergedTree = true).performClick()
        settle(model)
        onNodeWithTag("contacts-sorted-2", useUnmergedTree = true).assertTextEquals(" \u25BC")
        // A letter switches back to name order and picks the first contact under it.
        press(model, "alpha-M")
        onNodeWithTag("contacts-sorted-0", useUnmergedTree = true).assertIsDisplayed()
        onNodeWithTag("contacts-sorted-2", useUnmergedTree = true).assertDoesNotExist()
        assertEquals(setOf(cy), model.contactSelection)
        assertEquals(cy, model.selected!!.id)
        onNodeWithTag("contact-details-title").assertTextEquals("Cy Moss")
        press(model, "alpha-D")
        assertEquals(setOf(bo), model.contactSelection)
        // Spec "Jumping with the alphabet strip": S, far down the list, is picked and scrolled into view.
        press(model, "alpha-A") // back to the top
        onNodeWithTag("row-Sue Stone").assertDoesNotExist()
        press(model, "alpha-S")
        assertEquals(setOf(sue), model.contactSelection)
        onNodeWithTag("row-Sue Stone").assertIsDisplayed()
    }

    // 16.8: the layout as the mock-up, at 960 x 600 in Classic and Native: Category on the left and Look up at the right of
    // the top row; New contact and Edit contact (plain buttons) under the table on the left; the alphabet strip still
    // jumps (spec "Jumping with the alphabet strip"); "No contact matches" in the middle of the empty table.
    @Test
    fun theLayoutAsTheMockUp() = contactStyles(Size(960f, 600f)) { skin ->
        val model = model()
        contact("Ann", "Lee", "0113 496", "Work")
        contact("Bo", "Day")
        repeat(30) { contact("Filler", "Abbot %02d".format(it)) }
        val sue = contact("Sue", "Stone")
        contacts(model, skin)
        val category = onNodeWithTag("contact-category").getBoundsInRoot()
        val lookUp = onNodeWithTag("contact-lookup").getBoundsInRoot()
        val table = onNodeWithTag("contacts").getBoundsInRoot()
        val strip = onNodeWithTag("alpha").getBoundsInRoot()
        assertTrue(category.top < lookUp.bottom && lookUp.top < category.bottom, "Category and Look up on one row: $category $lookUp $table")
        assertTrue(lookUp.left > category.right && strip.right - lookUp.right < 16.dp, "Look up at the right (its tag is on the text inside the box): $lookUp, strip $strip")
        assertTrue(lookUp.bottom <= table.top, "the filters above the table")
        val new = onNodeWithTag("contact-new-item").getBoundsInRoot()
        val edit = onNodeWithTag("contact-edit").getBoundsInRoot()
        assertTrue(new.top >= table.bottom && edit.top >= table.bottom, "the buttons under the table")
        assertEquals(table.left.value, new.left.value, 1f)
        assertTrue(edit.left >= new.right && edit.top < new.bottom, "Edit beside New")
        val check = controlProblems("contact-buttons")
        assertTrue(check.visited == 2 && check.problems.isEmpty(), check.problems.joinToString())
        assertEquals(emptyList(), cutButtonLabels())
        // Edit is greyed until one contact is picked, then opens it.
        onNodeWithTag("contact-edit").assertIsNotEnabled()
        press(model, "alpha-S")
        assertEquals(setOf(sue), model.contactSelection)
        onNodeWithTag("row-Sue Stone").assertIsDisplayed()
        press(model, "contact-edit")
        onNodeWithTag("contact-window").assertIsDisplayed()
        assertEquals("Sue Stone", model.itemWindow!!.item.title)
        press(model, "contact-window-cancel")
        press(model, "contact-new-item")
        onNodeWithTag("contact-window").assertIsDisplayed()
        press(model, "contact-window-cancel")
        // New contact is a plain button, as the mock-up: no accent fill inside its border.
        val inside = onNodeWithTag("contact-new-item").captureToImage().toPixelMap().let { m -> m[m.width / 2, 3] }
        assertNotEquals(skin.colors.accent, inside)
        assertNotEquals(accentFillFor(skin.colors), inside)
        // With nothing to show, "No contact matches" sits in the middle of the empty table, the buttons still under it.
        type("contact-lookup", "zzz")
        settle(model)
        val empty = onNodeWithTag("contacts-empty").assertIsDisplayed().getBoundsInRoot()
        val emptyTable = onNodeWithTag("contacts").getBoundsInRoot()
        assertTrue(empty.top > emptyTable.top && empty.bottom < emptyTable.bottom, "inside the table: $empty $emptyTable")
        assertEquals(((emptyTable.left + emptyTable.right) / 2).value, ((empty.left + empty.right) / 2).value, 2f)
        assertEquals(((emptyTable.top + emptyTable.bottom) / 2).value, ((empty.top + empty.bottom) / 2).value, 2f)
        onNodeWithTag("contacts-empty").assertTextEquals("No contact matches")
        assertTrue(onNodeWithTag("contact-new-item").getBoundsInRoot().top >= emptyTable.bottom)
    }

    // 16.3: the category filter is a dropdown. Picking by click and by keys filters the table, the open list floats
    // over the table without moving it, and the notice is a message bar whose OK dismisses it; in Classic and Native.
    @Test
    fun theCategoryIsADropDownAndTheNoticeIsABar() = contactStyles { skin ->
        val model = model()
        val ann = contact("Ann", "Lee", "0113 496", "Work")
        val bo = contact("Bo", "Day", "0207 946", "Home")
        val di = contact("Di", "Hart")
        contacts(model, skin)
        assertDropDown("contact-category", "All categories")
        val table = onNodeWithTag("contacts").getBoundsInRoot()
        onNodeWithTag("contact-category").performClick()
        waitForIdle()
        onNodeWithTag("contact-category-list").assertIsDisplayed()
        assertEquals(table, onNodeWithTag("contacts").getBoundsInRoot(), "the open list leaves the table where it was")
        press(model, "contact-category-Work")
        onNodeWithTag("contact-category-list").assertDoesNotExist()
        assertEquals(listOf(ann), model.contactLines.map { it.id })
        assertDropDown("contact-category", "Work")
        // By keys: Enter opens the list, Home goes to All, Down to No category, Enter picks it.
        onNodeWithTag("contact-category").requestFocus()
        onNodeWithTag("contact-category").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        onNodeWithTag("contact-category-list").performKeyInput { pressKey(Key.MoveHome); pressKey(Key.DirectionDown); pressKey(Key.Enter) }
        settle(model)
        assertEquals(CategoryFilter.None, model.contactCategory)
        val ids = model.contactLines.map { it.id }
        assertTrue(di in ids && ann !in ids && bo !in ids)

        // A notice: a note typed here while a sync changed it is kept in a conflict note.
        openRow(model, "Di Hart")
        press(model, "contact-page-4")
        type("contact-body", "Mine")
        syncWrites(model, di) { it.body = "Theirs" }
        ok(model)
        onNodeWithTag("edit-notice-bar").assertIsDisplayed()
        onNodeWithTag("edit-notice").assertTextContains("conflict note", substring = true)
        press(model, "notice-ok")
        onNodeWithTag("edit-notice-bar").assertDoesNotExist()
        assertNull(model.editNotice)
    }

    // Look up and the category filter narrow the table; typing jumps to a name.
    @Test
    fun lookUpCategoryAndTypeToJump() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        val ann = contact("Ann", "Lee", "0113 496", "Work")
        val bo = contact("Bo", "Day", "0207 946", "Home")
        val cy = contact("Cy", "Moss", "", "Work")
        contacts(model)
        type("contact-lookup", "0207")
        settle(model)
        assertEquals(listOf(bo), model.contactLines.map { it.id })
        type("contact-lookup", "")
        settle(model)
        press(model, "contact-category")
        press(model, "contact-category-Work")
        assertEquals(setOf(ann, cy), model.contactLines.map { it.id }.toSet())
        press(model, "contact-category")
        press(model, "contact-category-all")
        assertEquals(4, model.contactLines.size) // with the fixture's Sam Field
        onNodeWithTag("row-Bo Day").performClick()
        settle(model)
        onNodeWithTag("contacts").performKeyInput { pressKey(Key.M) }
        settle(model)
        assertEquals(setOf(cy), model.contactSelection)
        // Enter opens the picked contact's window.
        onNodeWithTag("contacts").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        assertEquals(cy, model.itemWindow?.item?.id)
        assertFalse(model.itemWindow!!.isPrivate)
    }

    // 15.4: a bad birthday switches to the Dates tab, with the focus in it and the problem under it.
    @Test
    fun aBadBirthdaySwitchesToTheDatesTab() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        contacts(model)
        press(model, "contact-new-item")
        type("contact-FirstName", "Ann")
        press(model, "contact-page-2")
        type("birthday", "1990-02-31")
        press(model, "contact-page-0")
        val contacts = store.itemsWithRole(Role.CONTACT).size
        ok(model)
        onNodeWithTag("contact-window").assertIsDisplayed()
        onNodeWithTag("contact-page-2").assertIsSelected()
        onNodeWithTag("contact-problem").assertTextEquals("Type the birthday as YYYY-MM-DD, or MM-DD for no year")
        assertTrue(onNodeWithTag("contact-problem").getBoundsInRoot().top >= onNodeWithTag("birthday").getBoundsInRoot().bottom)
        onNodeWithTag("birthday").assertIsFocused()
        assertEquals(contacts, store.itemsWithRole(Role.CONTACT).size)
        press(model, "contact-window-cancel")

        // A name cleared, Save from another tab (15.8: the names are on the Contact tab): the Contact tab
        // is shown, the problem under First name, which gets the focus.
        contact("Bo", "Ek")
        model.reload()
        settle(model)
        openRow(model, "Bo Ek")
        type("contact-FirstName", "")
        type("contact-LastName", "")
        press(model, "contact-page-2")
        ok(model)
        onNodeWithTag("contact-page-0").assertIsSelected()
        onNodeWithTag("contact-problem").assertTextEquals("A contact needs a name")
        onNodeWithTag("contact-FirstName").assertIsFocused()
        assertEquals(contacts, store.itemsWithRole(Role.CONTACT).size - 1)
        press(model, "contact-window-cancel")

        // A new contact with no name is refused at First name (the model would refuse it too).
        val now = store.itemsWithRole(Role.CONTACT).size
        press(model, "contact-new-item")
        press(model, "contact-page-1")
        type("contact-City", "Leeds")
        ok(model)
        onNodeWithTag("contact-window").assertIsDisplayed()
        onNodeWithTag("contact-problem").assertTextEquals("A contact needs a name")
        assertTrue(onNodeWithTag("contact-problem").getBoundsInRoot().top >= onNodeWithTag("contact-FirstName").getBoundsInRoot().bottom)
        onNodeWithTag("contact-FirstName").assertIsFocused()
        assertEquals(now, store.itemsWithRole(Role.CONTACT).size)
    }

    // 15.5 review: Link, New in the contact window is a menu of New note / New task / New event.
    @Test
    fun linkNewIsAMenuInTheContactWindow() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        val ann = contact("Ann", "Lee")
        model.reload()
        contacts(model)
        openRow(model, "Ann Lee")
        press(model, "contact-page-5")
        onNodeWithTag("link-new-Task").assertDoesNotExist()
        press(model, "link-new")
        for (r in listOf("Note", "Task", "Event")) onNodeWithTag("link-new-$r").assertIsDisplayed()
        press(model, "link-new-Task")
        onNodeWithTag("link-new-title").performTextReplacement("Ring Ann")
        press(model, "link-new-ok")
        val ring = store.itemsWithRole(Role.TASK).first { store.item(it)!!.title == "Ring Ann" }
        assertTrue(store.linksOf(ann).any { it.other == ring })
    }

    // --- 15.8: the Contact dialog on the new parts ---

    // The header's built name, the tabs, five rows for three phones and two emails, the footer, and the focus in First name.
    @Test
    fun theContactDialogShowsEveryPhoneAndEmail() = contactStyles { skin ->
        val model = model()
        manyWays()
        model.reload()
        contacts(model, skin)
        openRow(model, "Priya Shah")
        onNodeWithTag("contact-window-type").assertTextEquals("Contact")
        onNodeWithTag("contact-shown-name").assertTextEquals("Priya Shah")
        onNodeWithTag("contact-FirstName").assertIsFocused()
        for (n in 0..5) onNodeWithTag("contact-page-$n").assertExists()
        onNodeWithTag("contact-page-0").assertIsSelected()
        for (g in listOf("contact-name", "contact-entries", "contact-organise")) shown(g).assertIsDisplayed()
        for ((tag, text) in listOf("phone-0" to "07700 900456", "phone-1" to "01632 960321", "phone-2" to "01632 960987", "email-0" to "priya@riverside.example", "email-1" to "priya.shah@example.com")) {
            shown(tag).assertIsDisplayed()
            assertEquals(text, textOf(tag))
        }
        onNodeWithTag("phone-3").assertDoesNotExist()
        onNodeWithTag("phone-label-0").assertTextEquals("Mobile")
        onNodeWithTag("phone-label-1").assertTextEquals("Work phone")
        onNodeWithTag("email-label-1").assertTextEquals("Home email")
        onNodeWithTag("phone-primary-0").assertIsSelected()
        onNodeWithTag("phone-primary-1").assertIsNotSelected()
        onNodeWithTag("email-primary-0").assertIsSelected()
        shown("contact-delete").assertIsDisplayed()
        shown("contact-new").assertIsDisplayed()
        // The old side buttons are gone; the header follows the names as they are typed.
        onNodeWithTag("contact-tags").assertDoesNotExist()
        onNodeWithTag("contact-links").assertDoesNotExist()
        type("contact-FirstName", "")
        onNodeWithTag("contact-shown-name").assertTextEquals("Shah")
        press(model, "contact-window-cancel")
        // A new contact: its type line, no Move to Trash.
        press(model, "contact-new-item")
        onNodeWithTag("contact-window-type").assertTextEquals("New contact")
        onNodeWithTag("contact-shown-name").assertTextEquals("New contact")
        onNodeWithTag("contact-delete").assertDoesNotExist()
        onNodeWithTag("contact-FirstName").assertIsFocused()
    }

    // Choosing Mobile in a phone's label dropdown saves label 3; making the second email primary moves it to the top.
    @Test
    fun aPhonesLabelFromTheDropdownAndASecondEmailMadePrimary() = contactStyles { skin ->
        val model = model()
        val priya = manyWays()
        model.reload()
        contacts(model, skin)
        openRow(model, "Priya Shah")
        press(model, "phone-label-1")
        for (name in listOf("Mobile", "Work phone", "Home phone", "Main phone", "Fax", "Pager", "Phone")) onNodeWithTag("phone-label-1-$name").assertExists()
        press(model, "phone-label-1-Mobile")
        onNodeWithTag("phone-label-1").assertTextEquals("Mobile")
        press(model, "email-primary-1")
        assertEquals("priya.shah@example.com", textOf("email-0"))
        onNodeWithTag("email-primary-0").assertIsSelected()
        ok(model)
        val c = store.item(priya)!!
        assertEquals(listOf(3, 3, 2), c.phones.map { it.label })
        assertEquals(listOf("01632 960321"), c.phones.filterIndexed { i, _ -> i == 1 }.map { it.text })
        assertEquals(listOf("priya.shah@example.com", "priya@riverside.example"), c.emails.map { it.text })
        assertEquals(listOf(2, 1), c.emails.map { it.label })
    }

    // Labels and custom fields from the device the dialog can't name are kept on a save that doesn't touch them.
    @Test
    fun unusualLabelsAndCustomFieldsRoundTrip() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        val c = Item(roles = Role.CONTACT, firstName = "Odd", lastName = "Labels")
        c.title = contactTitle(c)
        c.phones += LabelledText(9, "0800 111")
        c.emails += LabelledText(7, "odd@example.com")
        c.custom = mutableListOf("Shirt 12", "", "  spaced  ", "Line one\nline two")
        assertTrue(store.createItem(c))
        model.reload()
        contacts(model)
        openRow(model, "Odd Labels")
        onNodeWithTag("phone-label-0").assertTextEquals("Other")
        onNodeWithTag("email-label-0").assertTextEquals("Other")
        // One wording everywhere (15.8 review): the table's Primary column and the details pane say Other too.
        assertTrue(model.contactLines.single { it.id == c.id }.primary.contains("Other"), model.contactLines.toString())
        assertEquals(listOf("Other", "Other", "Phone", "Email"), listOf(phoneLabel(9), emailLabel(7), phoneLabel(0), emailLabel(0)))
        assertEquals(listOf("Other", "Other"), listOf(shortLabel(9, email = false), shortLabel(7, email = true)))
        press(model, "contact-page-3")
        assertEquals("Shirt 12", textOf("contact-Custom1"))
        press(model, "contact-page-0")
        type("contact-JobTitle", "Tester")
        ok(model)
        val back = store.item(c.id)!!
        assertEquals("Tester", back.jobTitle)
        assertEquals(listOf(LabelledText(9, "0800 111")), back.phones)
        assertEquals(listOf(LabelledText(7, "odd@example.com")), back.emails)
        assertEquals(listOf("Shirt 12", "", "  spaced  ", "Line one\nline two"), back.custom)
        // Picking a label replaces Other.
        openRow(model, "Odd Labels")
        press(model, "phone-label-0")
        press(model, "phone-label-0-Fax")
        ok(model)
        assertEquals(listOf(LabelledText(5, "0800 111")), store.item(c.id)!!.phones)
    }

    // Tags in the Organise group and the Links tab, without the old buttons; a typed tag counts as a change and Save adds it.
    @Test
    fun tagsAndLinksAreReachableAndATypedTagCounts() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        val ann = contact("Ann", "Lee")
        model.reload()
        contacts(model)
        openRow(model, "Ann Lee")
        shown("tag-input").performClick()
        onNodeWithTag("tag-input").performTextInput("Football")
        onNodeWithTag("contact-FirstName").performKeyInput { pressKey(Key.Escape) }
        settle(model)
        onNodeWithTag("contact-window-ask-save").assertIsDisplayed()
        press(model, "contact-window-ask-discard")
        onNodeWithTag("contact-window").assertDoesNotExist()
        assertTrue(store.tagsOf(ann).isEmpty())
        openRow(model, "Ann Lee")
        shown("tag-input").performClick()
        onNodeWithTag("tag-input").performTextInput("Parents")
        onNodeWithTag("tag-input").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        shown("tag-Parents").assertIsDisplayed()
        shown("tag-input").performClick()
        onNodeWithTag("tag-input").performTextInput("Football")
        press(model, "contact-page-5")
        onNodeWithTag("link-existing").assertIsDisplayed()
        onNodeWithTag("contact-window-ok").performClick()
        settle(model)
        onNodeWithTag("contact-window").assertDoesNotExist()
        assertEquals(listOf("Football", "Parents"), store.tagsOf(ann).map { store.tag(it)!!.name }.sorted())
    }

    // The date pickers open on the model's today, not the computer's. A birthday with no year (empty or MM-DD)
    // stays without one when a day is picked; a full date opens on its own month and stays a full date.
    @Test
    fun theDatePickersOpenOnTheModelsTodayAndKeepAYearlessDate() = runSkikoComposeUiTest(size = C_WINDOW) {
        val model = model()
        val ann = contact("Ann", "Lee")
        model.reload()
        contacts(model)
        openRow(model, "Ann Lee")
        press(model, "contact-page-2")
        // Empty: the model's January 2027, and a picked day is written as MM-DD.
        press(model, "birthday-pick")
        onNodeWithTag("birthday-month-2027-01-05").assertExists()
        press(model, "birthday-month-2027-01-20")
        onNodeWithTag("birthday").assertTextEquals("01-20")
        onNodeWithTag("birthday-words").assertTextEquals("20 January, every year")
        // MM-DD: the popup opens on that month of this year, and a picked day stays MM-DD.
        type("birthday", "03-14")
        press(model, "birthday-pick")
        onNodeWithTag("birthday-month-2027-03-14").assertExists()
        press(model, "birthday-month-2027-03-15")
        onNodeWithTag("birthday").assertTextEquals("03-15")
        // A full date: its own month, and a picked day keeps the year.
        type("anniversary", "2015-06-20")
        press(model, "anniversary-pick")
        onNodeWithTag("anniversary-month-2015-06-20").assertExists()
        press(model, "anniversary-month-2015-06-21")
        onNodeWithTag("anniversary").assertTextEquals("2015-06-21")
        onNodeWithTag("anniversary-words").assertTextEquals("Sunday 21 June")
        ok(model)
        assertEquals(315, store.item(ann)!!.birthday) // no year
        assertEquals(20150621, store.item(ann)!!.anniversary)
    }

    // The tabs in the slot; on a tall window the body is capped, one height on every tab, and the note fills it.
    @Test
    fun theContactDialogsTabsAndCappedBody() = contactStyles(Size(1100f, 1300f)) { skin ->
        val model = model()
        manyWays()
        model.reload()
        contacts(model, skin)
        openRow(model, "Priya Shah")
        fun bounds(tag: String) = onNodeWithTag(tag).getBoundsInRoot()
        fun height(tag: String) = bounds(tag).let { it.bottom - it.top }
        assertTrue(bounds("contact-shown-name").bottom <= bounds("contact-page-0").top)
        assertTrue(bounds("contact-page-0").bottom <= bounds("contact-window-body").top)
        val first = height("contact-window-body")
        assertTrue(first <= DIALOG_FILL_BODY.dp, "the body is $first high")
        for (n in 1..5) {
            press(model, "contact-page-$n")
            assertEquals(first, height("contact-window-body"), "tab $n")
        }
        press(model, "contact-page-4")
        assertTrue(height("contact-body") > first - 60.dp, "the note box is ${height("contact-body")} of $first")
        type("contact-body", "Kit sizes")
        onNodeWithTag("contact-page-4-badge", useUnmergedTree = true).assertExists()
        assertTrue(bounds("contact-window-footer").bottom <= onRoot().getBoundsInRoot().bottom)
    }

    // 15.8: the Primary label and the dates hint (secondary) read at 4.5:1 in a group, in every skin.
    @Test
    fun theContactDialogsTextHasEnoughContrast() {
        val problems = mutableListOf<String>()
        for (skin in listOf(LightSkin, DarkSkin, NativeLightSkin, NativeDarkSkin)) {
            val c = skin.colors
            val group = if (skin.style == SkinStyle.Fluent) c.sidebar.compositeOver(c.background) else c.background
            val r = contrastRatio(c.secondary, group)
            if (r < 4.5) problems += "${skin.name}: Primary and the dates hint are ${"%.2f".format(r)}:1"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // 15.10 (mock-up view j): the contact's details pane in groups, with Edit... next to Hide details.
    @Test
    fun theDetailsPaneReadsTheContactAndEditOpensItsDialog() = contactStyles { skin ->
        val model = model()
        val priya = manyWays()
        assertTrue(store.tagItem(priya, "Football"))
        contacts(model, skin)
        if (model.selected?.has(Role.CONTACT) != true) {
            onNodeWithTag("contact-details-title").assertTextEquals("No contact picked")
            onNodeWithTag("contact-details-edit").assertIsNotEnabled()
        }
        press(model, "row-Priya Shah")
        onNodeWithTag("contact-details-title").assertTextEquals("Priya Shah")
        onNodeWithTag("contact-details-type").assertTextEquals("Contact \u00B7 Club secretary, Riverside Juniors FC")
        onNodeWithTag("contact-details-phones").assertExists()
        onNodeWithTag("contact-details-organise").assertExists()
        onNodeWithTag("contact-details-tag-Football").assertExists()
        model.syncRunning = true
        settle(model)
        onNodeWithTag("contact-details-edit").assertIsEnabled()
        model.syncRunning = false
        settle(model)
        press(model, "contact-details-edit")
        onNodeWithTag("contact-window").assertIsDisplayed()
        assertEquals(priya, model.itemWindow?.item?.id)
        model.closeWindow()
        settle(model)
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.D) } }
        settle(model)
        onNodeWithTag("contact-details").assertDoesNotExist()
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.D) } }
        settle(model)
        onNodeWithTag("contact-details").assertIsDisplayed()
    }

    // 15.10: with no contact picked, the pane's Edit... is greyed.
    @Test
    fun withNoContactPickedEditIsGreyed() = contactStyles { skin ->
        val model = model()
        contacts(model, skin)
        model.select(null)
        settle(model)
        onNodeWithTag("contact-details-title").assertTextEquals("No contact picked")
        onNodeWithTag("contact-details-edit").assertIsNotEnabled()
    }

    // 15.11 review: every control in the Contact dialog, on every tab, has a role (or is a text box) and a name.
    @Test
    fun everyControlInTheContactDialogHasARoleAndAName() = contactStyles { skin ->
        val model = model()
        manyWays()
        contacts(model, skin)
        openRow(model, "Priya Shah")
        val problems = mutableListOf<String>()
        val least = listOf(20, 9, 7, 9, 7, 7)
        for (page in 0..5) {
            press(model, "contact-page-$page")
            val check = controlProblems("contact-window")
            assertTrue(check.visited >= least[page], "tab $page: only ${check.visited} controls seen")
            problems += check.problems.map { "tab $page: $it" }
        }
        assertTrue(problems.isEmpty(), problems.distinct().joinToString("\n"))
    }
}
