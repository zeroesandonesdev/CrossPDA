package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.skin.HubTheme
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.platform.ClipboardManager
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.SemanticsNodeInteraction
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.rightClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.text.AnnotatedString
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.StoreFiles
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.WallClock
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.HubSession
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.HubSync
import org.crosspda.hub.sync.pair
import org.crosspda.hub.sync.runSession
import java.io.File
import java.nio.file.Files
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

private val DETAIL_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

/** The store's clock; tests move it on so a later change is newer. */
private class DetailClock(var now: Long = 1_798_804_800_000) : WallClock {
    override fun nowMs() = now
}

/** Files whose append number [failAt] (counting from 0) fails, once. */
private class FailOnce(private val inner: StoreFiles) : StoreFiles by inner {
    var appends = 0
    var failAt = -1
    override fun append(path: String, data: ByteArray): Boolean = if (appends++ == failAt) false else inner.append(path, data)
}

private const val DETAIL_TODAY = 20270105

/** Main.kt's window, at density 1; the editor scrolls, so rows are scrolled to before a click. */
private val DETAIL_WINDOW = Size(1100f, 720f)

/** Task 9.4: the Details panel and Link actions, with the `basic` fixture and a fake device. */
@OptIn(ExperimentalTestApi::class)
class DetailsTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private lateinit var dir: File
    private lateinit var store: PimStore
    private val clock = DetailClock()
    private val files = FailOnce(JvmFiles())
    private lateinit var sync: HubSync

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        folders.forEach { it.deleteRecursively() }
    }

    /** The `basic` fixture in a temp store folder with a real HubSync, as the app opens it. */
    private fun basicModel(): AppModel {
        dir = Files.createTempDirectory("hub-details").toFile().also { folders += it }
        DETAIL_FIXTURES.resolve("logs/basic.log").copyTo(File(dir, "records-1.log"))
        store = PimStore(files, clock, SecureRandomSource, dir.path).also {
            assertNotEquals(Log.OpenStatus.Failed, it.open().log.status)
            // As the hub at open: the fixture's note-and-task "Plan the shed" becomes a note and a task (tasks-without-notebooks D4).
            assertEquals(0, it.tidyTasks())
        }
        val peers = SyncFile(JvmFiles(), dir.path, store.clock) { store.copyId }
        assertTrue(peers.open())
        sync = HubSync(store, peers) { DETAIL_TODAY }
        return AppModel(store, Any(), sync, today = { DETAIL_TODAY }, nowMs = { clock.now }).also { models += it }
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        model.awaitIdle()
        waitForIdle()
        model.awaitIdle()
        waitForIdle()
    }

    private fun ComposeUiTest.node(tag: String): SemanticsNodeInteraction = onNodeWithTag(tag).also { n -> runCatching { n.performScrollTo() } }

    private fun ComposeUiTest.click(model: AppModel, tag: String) {
        node(tag).performClick()
        settle(model)
    }

    /** A click on a control outside any scrolling part (the event window's buttons). */
    private fun ComposeUiTest.press(model: AppModel, tag: String) {
        onNodeWithTag(tag).performClick()
        settle(model)
    }

    private fun ComposeUiTest.open(model: AppModel, section: Section, title: String) {
        click(model, "section-${section.name}")
        click(model, "row-$title")
    }

    /** Tasks, then a double click on the task's row: its edit window opens (redesign group 5). */
    private fun ComposeUiTest.openTask(model: AppModel, title: String) {
        click(model, "section-Tasks")
        onNodeWithTag("row-$title").performMouseInput { doubleClick() }
        settle(model)
        onNodeWithTag("task-window").assertIsDisplayed()
    }

    private fun ComposeUiTest.okTask(model: AppModel) {
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
    }

    /** The table's menu on [title]'s row. */
    private fun ComposeUiTest.taskMenu(model: AppModel, title: String, entry: String) {
        onNodeWithTag("row-$title").performMouseInput { rightClick() }
        waitForIdle()
        press(model, "tasks-menu-$entry")
    }

    private fun ComposeUiTest.show(model: AppModel) {
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
    }

    // A task first: after the tidy, "Plan the shed" is a note and a task.
    private fun id(title: String): RecordId = store.itemsWithRole(0xFF, PimStore.Hidden.Include).filter { store.item(it)!!.title == title }
        .sortedByDescending { store.item(it)!!.has(Role.TASK) }.first()

    private fun attached(a: RecordId, b: RecordId) = store.linksOf(a).any { it.type == LinkType.Attached && it.other == b }

    // --- The hub-app scenario ---

    /**
     * A note becomes a task as on the device since design D40 (owner
     * 2026-12-25, "follow the device"): on the desktop, Link, New task on a
     * synced note with an attachment link, then the task's due date. After a
     * sync the device holds the note, its text byte for byte, and a separate
     * task with the same IDs, attached to it, listed in Tasks and in the
     * Calendar's Tasks mode on its due date. (The fake device holds no
     * attachment files, so only the link text is checked.)
     */
    @Test
    fun aNoteGetsALinkedTaskThatSyncsToTheDevice() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        val body = "Quote attached:\n![quote.pdf](:/0123456789abcdef0123456789abcdef)\nCall back Monday."
        val note = Item(title = "Shed quote", body = body, roles = Role.NOTE)
        assertTrue(dev.store.createItem(note))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        hub.clock.now += 60_000
        dev.clock.now += 60_000

        store = hub.store
        val model = AppModel(hub.store, Any(), hub.sync, today = { 20261224 }, nowMs = { hub.clock.now }).also { models += it }
        show(model)
        open(model, Section.Notes, "Shed quote")
        click(model, "link-add") // 15.9: the strip's "+ Link" menu
        click(model, "link-new-Task")
        node("link-new-title").performTextInput("Sign the shed quote")
        click(model, "link-new-ok")
        val task = id("Sign the shed quote")
        assertEquals(Section.Tasks, model.section) // the new task is open, in its window
        assertEquals(task, model.selected?.id)
        assertEquals(task, model.itemWindow?.item?.id)
        node("task-due").performTextReplacement("2026-12-30")
        okTask(model)
        model.awaitIdle()

        val r = runSession(hub, dev)
        assertEquals(true, r.hub?.ok, "${r.hub} ${dev.abort}")
        val d = dev.store
        val n = assertNotNull(d.item(note.id))
        assertEquals(Role.NOTE, n.roles)
        assertEquals("Shed quote", n.title)
        assertEquals(note.changed, n.changed) // the note itself was not written
        assertContentEquals(body.encodeToByteArray(), n.body.encodeToByteArray(), "attachment link text")
        val t = assertNotNull(d.item(task)) // the hub's ID on the device
        assertEquals(Role.TASK, t.roles)
        assertEquals(20261230, t.dueDate)
        assertTrue(t.notebook.isZero) // in no notebook (tasks-without-notebooks D1)
        assertTrue(d.linksOf(note.id).any { it.type == LinkType.Attached && it.other == task && it.outgoing })
        assertTrue(task in d.itemsWithRole(Role.TASK))
        val day = calendarDays(d, 20261230, 20261230, 20261224, CalendarMode.Tasks, java.time.ZoneOffset.UTC) { "" }.single()
        assertTrue(day.entries.any { it.item == task })
    }

    // --- Tags, Private, Repeat, Copy, Move ---

    /** Owner 2026-12-25, "plain tags on desktop": every tag shows, and none goes unless removed (now in the task window). */
    @Test
    fun anItemKeepsAllItsTagsAndEachIsAddedOrRemovedAlone() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        val gravel = id("Order gravel")
        for (t in listOf("paving", "joplin")) assertTrue(store.tagItem(gravel, t))
        show(model)
        openTask(model, "Order gravel")
        fun names() = store.tagsOf(gravel).map { store.tag(it)!!.name }.sorted()
        assertEquals(listOf("garden", "joplin", "paving"), model.selectedTags.map { it.name })
        // Other edits leave the tags alone.
        click(model, "priority-3")
        click(model, "task-repeat")
        click(model, "task-repeat-Weekly")
        click(model, "private")
        okTask(model)
        assertEquals(listOf("garden", "joplin", "paving"), names())
        openTask(model, "Order gravel")
        node("tag-input").performTextInput("Shed")
        node("tag-input").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        okTask(model)
        assertEquals(listOf("Shed", "garden", "joplin", "paving"), names())
        openTask(model, "Order gravel")
        click(model, "tag-remove-joplin")
        okTask(model)
        assertEquals(listOf("Shed", "garden", "paving"), names())
        // No cascade: the parent's tag changes don't reach its subtask.
        assertTrue(store.tagsOf(id("Measure the path")).isEmpty())
    }

    @Test
    fun aNewSubtaskTakesItsParentsTagsAndPrivacy() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        val gravel = id("Order gravel")
        assertTrue(store.tagItem(gravel, "paving"))
        assertTrue(store.saveItem(store.item(gravel)!!.apply { isPrivate = true }))
        show(model)
        click(model, "section-Tasks")
        taskMenu(model, "Order gravel", "New subtask")
        onNodeWithTag("task-title").performTextReplacement("Rake it")
        okTask(model)
        val rake = store.item(id("Rake it"))!!
        assertEquals(listOf("garden", "paving"), store.tagsOf(rake.id).map { store.tag(it)!!.name }.sorted())
        assertTrue(rake.isPrivate)
        assertEquals(gravel, store.parentOf(rake.id))
    }

    @Test
    fun withNoPinAPrivateItemStaysListedAndCanBeUnticked() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        val fence = id("Fence posts")
        click(model, "private")
        assertTrue(store.item(fence)!!.isPrivate)
        // No PIN: private items are shown, as on the device (PimService::setPrivateShown).
        node("row-Fence posts").assertIsDisplayed()
        assertEquals(fence, model.selected?.id)
        // Linked items show it too.
        openTask(model, "Order gravel")
        press(model, "task-page-2")
        node("linked-Fence posts").assertIsDisplayed()
        click(model, "linked-Fence posts") // nothing typed: the window closes and the note opens
        assertEquals(Section.Notes, model.section)
        click(model, "private")
        assertFalse(store.item(fence)!!.isPrivate)
    }

    @Test
    fun withAPinAnItemMadePrivateStaysOpenButLeavesTheList() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        show(model)
        open(model, Section.Notes, "Fence posts")
        val fence = id("Fence posts")
        click(model, "private")
        assertTrue(store.item(fence)!!.isPrivate)
        onNodeWithTag("row-Fence posts").assertDoesNotExist()
        assertEquals(fence, model.selected?.id) // still open here (PimRecordSettings.cpp togglePrivateItem)
        click(model, "row-Plan the shed")
        click(model, "section-Notes")
        assertNull(model.selected?.takeIf { it.id == fence })
        onNodeWithTag("row-Fence posts").assertDoesNotExist()
    }

    @Test
    fun aTaskRepeatIsSetOnDaysAndCleared() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        openTask(model, "Measure the path")
        val path = id("Measure the path")
        click(model, "task-repeat")
        click(model, "task-repeat-Weekly")
        okTask(model)
        store.item(path)!!.let {
            assertEquals("FREQ=WEEKLY", it.repeatRule)
            assertEquals(DETAIL_TODAY, it.dueDate) // no due date before: today's
            assertEquals(20270104, it.lastHandled) // counts from today
        }
        // Every X day: today (Tuesday) is ticked; add Thursday.
        openTask(model, "Measure the path")
        click(model, "task-weekday-Thu")
        okTask(model)
        assertEquals("FREQ=WEEKLY;BYDAY=TU,TH", store.item(path)!!.repeatRule)
        openTask(model, "Measure the path")
        click(model, "task-repeat")
        click(model, "task-repeat-None")
        okTask(model)
        store.item(path)!!.let {
            assertEquals("", it.repeatRule)
            assertNull(it.lastHandled)
        }
        // From another repeat, the due date's own day alone is every Tuesday: the device writes
        // that as plain every week (weekdaysRuleText).
        openTask(model, "Measure the path")
        click(model, "task-repeat")
        click(model, "task-repeat-Monthly")
        // The weekday chips are only for Every week; from another repeat, Every week ticks the due date's own day.
        onNodeWithTag("task-weekday-Tue").assertDoesNotExist()
        click(model, "task-repeat")
        click(model, "task-repeat-Weekly")
        okTask(model)
        assertEquals("FREQ=WEEKLY", store.item(path)!!.repeatRule)
        openTask(model, "Measure the path")
        click(model, "task-weekday-Fri")
        okTask(model)
        assertEquals("FREQ=WEEKLY;BYDAY=TU,FR", store.item(path)!!.repeatRule)
    }

    @Test
    fun pickingTheSameTaskRepeatAgainChangesNothing() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        openTask(model, "Measure the path")
        val path = id("Measure the path")
        click(model, "task-repeat")
        click(model, "task-repeat-Daily")
        okTask(model)
        // A missed date: due from 2026-12-20, handled up to the 28th.
        clock.now += 1000
        assertTrue(store.saveItem(store.item(path)!!.apply { dueDate = 20261220; lastHandled = 20261228 }))
        settle(model)
        assertEquals(20270104, store.taskDue(path, DETAIL_TODAY).missed) // the latest missed date
        // The dialog's dropdown (15.5 review): the choice shown picked again changes nothing, so the start isn't reset to today.
        openTask(model, "Measure the path")
        click(model, "task-repeat")
        click(model, "task-repeat-Daily")
        onNodeWithTag("task-repeat-list").assertDoesNotExist()
        okTask(model)
        assertEquals(20261228, store.item(path)!!.lastHandled)
        assertEquals(20261220, store.item(path)!!.dueDate)
        assertEquals(20270104, store.taskDue(path, DETAIL_TODAY).missed)
    }

    @Test
    fun anEventsOwnWeekdayMakesItRepeatThatDay() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        click(model, "section-Calendar")
        val merchant = id("Builders' merchant") // Saturday 2027-01-09
        model.openEventWindow(merchant)
        settle(model)
        // The weekday chips are shown for Every week (15.7).
        click(model, "event-repeat")
        click(model, "repeat-Weekly")
        click(model, "weekday-Sat")
        press(model, "event-window-ok")
        assertEquals("FREQ=WEEKLY", store.item(merchant)!!.repeatRule) // every Saturday, as the device writes it
        assertEquals(20270109, store.item(merchant)!!.startDate)
        model.openEventWindow(merchant, 20270109)
        settle(model)
        click(model, "weekday-Mon")
        press(model, "event-window-ok")
        press(model, "scope-all") // repeat belongs to every date
        assertEquals("FREQ=WEEKLY;BYDAY=MO,SA", store.item(merchant)!!.repeatRule)
    }

    @Test
    fun copyPutsTheTitleAndTextOnTheClipboard() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        var copied: String? = null
        val clipboard = object : ClipboardManager {
            override fun getText(): AnnotatedString? = copied?.let { AnnotatedString(it) }
            override fun setText(annotatedString: AnnotatedString) {
                copied = annotatedString.text
            }
        }
        setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme { HubApp(model) {} } } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        click(model, "note-more") // 15.9: Copy is in the strip's More menu
        click(model, "copy")
        assertEquals("Fence posts\n\nNeed 12 posts.\nTreated, 2.4 m.", copied)
    }

    @Test
    fun moveToANewNotebook() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        click(model, "notebook-picker")
        click(model, "pick-new") // 15.9: New notebook... at the end of the dropdown
        node("move-new-notebook").performTextInput("Shed")
        click(model, "move-new-ok")
        val shed = notebookNamed(store, "Shed")
        assertNotNull(shed)
        assertEquals(shed, store.item(id("Fence posts"))!!.notebook)
        // A name that exists (case ignored) is that notebook, not a second one.
        click(model, "notebook-picker")
        click(model, "pick-new") // 15.9: New notebook... at the end of the dropdown
        node("move-new-notebook").performTextInput("garden")
        click(model, "move-new-ok")
        assertEquals(notebookNamed(store, "Garden"), store.item(id("Fence posts"))!!.notebook)
        assertEquals(1, store.childNotebooks(RecordId.ZERO).count { store.notebook(it)!!.name.equals("garden", ignoreCase = true) })
    }

    @Test
    fun aFailedMoveTakesTheNewNotebookAway() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        val fence = id("Fence posts")
        val was = store.item(fence)!!.notebook
        click(model, "notebook-picker")
        click(model, "pick-new") // 15.9: New notebook... at the end of the dropdown
        node("move-new-notebook").performTextInput("Shed")
        files.failAt = files.appends + 1 // the notebook is written, the moved note is not
        click(model, "move-new-ok")
        assertEquals(was, store.item(fence)!!.notebook)
        assertNull(notebookNamed(store, "Shed"))
        assertTrue(model.editError!!.startsWith("New notebook not saved"))
    }

    @Test
    fun namesAreCutAsTheDeviceKeyboardCutsThem() {
        assertEquals("a".repeat(40), typedName("a".repeat(41), TAG_NAME_MAX))
        assertEquals("é".repeat(30), typedName("é".repeat(31), NOTEBOOK_NAME_MAX)) // 2 bytes each, never half a one
        assertEquals("ab", typedName("  ab  ", TAG_NAME_MAX))
        assertNull(typedName("   ", TAG_NAME_MAX))
    }

    // 16.12 review: a pasted note's title and body as the device's noteFromEditor makes them (PimNoteEdit.cpp):
    // the line as it shows, code fences skipped, the 60-byte cut at a word, the body as it is.
    @Test
    fun aPastedNoteIsSplitAsTheDeviceSplitsIt() {
        // Blank lines skipped; the body exactly as it comes, nothing trimmed.
        assertEquals("Shopping" to "- eggs\n", noteFromText("\n  Shopping \n- eggs\n"))
        assertNull(noteFromText(" \n \n"))
        // Markers left out of the title.
        assertEquals("Shopping" to "eggs", noteFromText("# Shopping\neggs"))
        assertEquals("Milk" to "", noteFromText("- Milk"))
        assertEquals("Call Ann" to "x", noteFromText("- [ ] Call Ann\nx"))
        assertEquals("Very important" to "", noteFromText("**Very** _important_"))
        // A code fence is skipped; a title from code keeps the whole text as the body.
        val code = "```\nval x = 1\n```\nafter"
        assertEquals("val x = 1" to code, noteFromText(code))
        // A space exactly at byte 60 keeps all 60 bytes.
        val sixty = "a".repeat(60)
        assertEquals(sixty to "$sixty more", noteFromText("$sixty more"))
        // Longer: cut at the last space before the limit, and the body keeps the whole text.
        val long = "word ".repeat(20).trim() // 99 bytes
        assertEquals("word ".repeat(12).trim() to "$long\nmore", noteFromText("$long\nmore"))
        // No space: whole characters only, never half of a 2-byte one.
        val accents = "é".repeat(40)
        assertEquals("é".repeat(30) to accents, noteFromText(accents))
        val (cutTitle, _) = noteFromText("a" + "é".repeat(40))!!
        assertEquals("a" + "é".repeat(29), cutTitle) // byte 60 starts no character: back to 59
        assertTrue(cutTitle.encodeToByteArray().size <= NOTE_TITLE_MAX)
    }

    @Test
    fun detailsShowWhenTheItemWasMadeAndChanged() {
        val item = Item(title = "x", roles = Role.NOTE).apply { created = 1_798_804_800_000; changed = 1_798_808_400_000 }
        assertEquals("Made 2027-01-01 12:00 · Changed 2027-01-01 13:00", madeAndChanged(item, java.time.ZoneOffset.UTC))
    }

    // --- Last subtask done ---

    // The subtask is ticked in the Tasks table (it was ticked in the hosted parent's subtask list).
    @Test
    fun theLastSubtaskDoneOffersTheParent() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        click(model, "section-Tasks")
        press(model, "task-show-1") // All: a done subtask stays listed to be unticked
        val gravel = id("Order gravel")
        press(model, "task-check-Measure the path")
        onNodeWithTag("parent-offer").assertIsDisplayed()
        assertEquals(gravel, model.parentOffer?.id)
        assertFalse(store.item(gravel)!!.done) // offered, never ticked
        press(model, "parent-leave")
        onNodeWithTag("parent-offer").assertDoesNotExist()
        assertFalse(store.item(gravel)!!.done)

        press(model, "task-check-Measure the path") // undone: no offer
        onNodeWithTag("parent-offer").assertDoesNotExist()
        press(model, "task-check-Measure the path")
        press(model, "parent-done")
        assertTrue(store.item(gravel)!!.done)
    }

    @Test
    fun theParentOfferFromTheSubtaskOpenedInTheListGoesWithTheSelection() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        // The subtask is picked in the table and ticked in its window.
        openTask(model, "Measure the path")
        click(model, "task-done")
        okTask(model)
        assertTrue(store.item(id("Measure the path"))!!.done)
        // Done leaves the Open list; the offer stays until another item is picked.
        onNodeWithTag("parent-offer").assertIsDisplayed()
        assertEquals(id("Order gravel"), model.parentOffer?.id)
        click(model, "row-Plan the shed")
        onNodeWithTag("parent-offer").assertDoesNotExist()
        assertNull(model.parentOffer)
        assertFalse(store.item(id("Order gravel"))!!.done)
    }

    // Review M2: an offered parent that becomes hidden-private (a PIN set, or Hide private) is offered no more.
    @Test
    fun theParentOfferGoesWhenTheParentIsHiddenAsPrivate() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        val gravel = id("Order gravel")
        assertTrue(store.saveItem(store.item(gravel)!!.apply { isPrivate = true }))
        show(model)
        click(model, "section-Tasks")
        press(model, "task-show-1")
        press(model, "task-check-Measure the path")
        assertEquals(gravel, model.parentOffer?.id) // no PIN: private items show
        // Hide private clears the offer.
        model.hidePrivate()
        settle(model)
        assertNull(model.parentOffer)
        press(model, "task-check-Measure the path") // undone
        press(model, "task-check-Measure the path") // done again: offered again
        assertEquals(gravel, model.parentOffer?.id)
        // A PIN set elsewhere hides the parent: the offer goes with the next read.
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        settle(model)
        assertNull(model.parentOffer)
        onNodeWithTag("parent-offer").assertDoesNotExist()
        // Not through the model either.
        model.markParentDone(gravel)
        settle(model)
        assertFalse(store.item(gravel)!!.done)
    }

    // Review L7: a window over an item that becomes hidden-private closes without saving.
    @Test
    fun aWindowClosesWhenItsItemIsHiddenAsPrivate() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        val shed = id("Plan the shed")
        assertTrue(store.saveItem(store.item(shed)!!.apply { isPrivate = true }))
        show(model)
        openTask(model, "Plan the shed")
        onNodeWithTag("task-title").performTextReplacement("Plan the big shed")
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        settle(model)
        assertNull(model.itemWindow)
        onNodeWithTag("task-window").assertDoesNotExist()
        assertTrue(model.editNotice!!.contains("closed without saving"), model.editNotice)
        assertEquals("Plan the shed", store.item(shed)!!.title)
        // An event window too.
        val merchant = id("Builders' merchant")
        assertTrue(store.setPin(null))
        model.reload()
        settle(model)
        click(model, "section-Calendar")
        model.openEventWindow(merchant)
        settle(model)
        onNodeWithTag("event-window").assertIsDisplayed()
        assertTrue(store.saveItem(store.item(merchant)!!.apply { isPrivate = true }))
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        settle(model)
        assertNull(model.itemWindow)
        onNodeWithTag("event-window").assertDoesNotExist()
    }

    // tasks-without-notebooks 6.3: the fixture's note-and-task, split by the tidy at open, shows its task as a link chip
    // in the note's info strip; a click opens the Task dialog.
    @Test
    fun aSplitNoteShowsItsTaskAsALinkChip() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        val task = id("Plan the shed")
        val note = store.itemsWithRole(Role.NOTE).single { store.item(it)!!.title == "Plan the shed" }
        assertEquals(Role.NOTE, store.item(note)!!.roles)
        assertEquals(Role.TASK, store.item(task)!!.roles)
        open(model, Section.Notes, "Plan the shed")
        assertEquals(note, model.selected?.id)
        click(model, "linked-Plan the shed")
        assertEquals(Section.Tasks, model.section)
        assertEquals(task, model.itemWindow?.item?.id)
        onNodeWithTag("task-window").assertIsDisplayed()
    }

    // --- Links ---

    @Test
    fun linkNewMakesTheItemLinkedAndOpensIt() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        val fence = id("Fence posts")
        click(model, "link-add") // 15.9: the strip's "+ Link" menu
        click(model, "link-new-Task")
        node("link-new-title").performTextInput("Call the supplier")
        click(model, "link-new-ok")
        val call = id("Call the supplier")
        assertTrue(attached(fence, call))
        assertTrue(store.item(call)!!.notebook.isZero) // a task is in no notebook (tasks-without-notebooks D1)
        assertEquals(Section.Tasks, model.section)
        assertEquals(call, model.selected?.id)
        assertEquals(call, model.itemWindow?.item?.id) // in its window
        // Linked both ways: the task shows the note, and following it goes back.
        press(model, "task-page-2")
        click(model, "linked-Fence posts")
        assertEquals(Section.Notes, model.section)
        assertEquals(fence, model.selected?.id)
        node("linked-Call the supplier").assertIsDisplayed()
    }

    @Test
    fun aLaterStepThatFailsIsReportedAsWhatItIs() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        click(model, "link-add") // 15.9: the strip's "+ Link" menu
        click(model, "link-new-Task")
        node("link-new-title").performTextInput("Call the supplier")
        files.failAt = files.appends + 1 // the task is written, its link is not
        click(model, "link-new-ok")
        val call = id("Call the supplier")
        assertFalse(attached(id("Fence posts"), call))
        assertTrue(model.editError!!.startsWith("\"Call the supplier\" made, but not linked"), model.editError)
        assertEquals(call, model.selected?.id)
        press(model, "task-window-cancel")

        files.failAt = files.appends + 2 // the subtask and its link are written, its tag is not
        model.newSubtask(id("Order gravel"), "Rake it") // the table menu's New subtask, with a title
        settle(model)
        okTask(model) // a draft until OK
        val rake = id("Rake it")
        assertEquals(id("Order gravel"), store.parentOf(rake))
        assertTrue(store.tagsOf(rake).isEmpty())
        assertTrue(model.editError!!.startsWith("Subtask \"Rake it\" made, but not tagged garden"), model.editError)
    }

    @Test
    fun aWarningArrivesWhenASessionQueuedTheEdit() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        click(model, "link-add") // 15.9: the strip's "+ Link" menu
        click(model, "link-new-Task")
        node("link-new-title").performTextInput("Call the supplier")
        // A session holds the store (HubSync.begin/end are internal to the shared module).
        val session = sync.session(RecordId.random(SecureRandomSource))
        val begin = HubSync::class.java.getMethod("begin\$crosspda_hub_shared", HubSession::class.java)
        val end = HubSync::class.java.getMethod("end\$crosspda_hub_shared", HubSession::class.java)
        assertEquals(true, begin.invoke(sync, session))
        click(model, "link-new-ok")
        assertTrue(store.itemsWithRole(Role.TASK).none { store.item(it)!!.title == "Call the supplier" }) // queued
        files.failAt = files.appends + 1 // when it runs: the task is written, its link is not
        end.invoke(sync, session)
        model.reload() // as SessionDone does
        settle(model)
        val call = id("Call the supplier")
        assertEquals(call, model.selected?.id) // opened from the queued edit
        assertTrue(model.editError!!.startsWith("\"Call the supplier\" made, but not linked"), model.editError)
    }

    // --- Private items stay hidden with a PIN set ---

    @Test
    fun withAPinLinksAndParentsHideAPrivateItem() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        val gravel = id("Order gravel")
        val fence = id("Fence posts")
        assertTrue(store.saveItem(store.item(fence)!!.apply { isPrivate = true }))
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        show(model)
        openTask(model, "Order gravel")
        press(model, "task-page-2")
        onNodeWithTag("linked-Fence posts").assertDoesNotExist()
        press(model, "task-window-cancel")
        onNodeWithTag("task-details-linked-Fence posts").assertDoesNotExist()
        assertTrue(model.linked.isEmpty())
        // Not through the model either: the hidden item's link stays.
        model.unlink(gravel, fence)
        model.replaceLink(gravel, fence, id("Plan the shed"))
        settle(model)
        assertTrue(attached(gravel, fence))
        assertFalse(attached(gravel, id("Plan the shed")))
        assertTrue(model.editError!!.contains("private"), model.editError)

        // A private parent: no parent row, and its last subtask done offers nothing.
        assertTrue(store.saveItem(store.item(gravel)!!.apply { isPrivate = true }))
        model.reload()
        settle(model)
        openTask(model, "Measure the path")
        assertNull(model.parentTask)
        onNodeWithTag("parent-task").assertDoesNotExist()
        click(model, "task-done")
        okTask(model)
        assertTrue(store.item(id("Measure the path"))!!.done)
        assertNull(model.parentOffer)
        onNodeWithTag("parent-offer").assertDoesNotExist()
    }

    @Test
    fun withAPinAnEventMadePrivateStaysOpenInTheCalendar() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        show(model)
        click(model, "section-Calendar")
        val merchant = id("Builders' merchant")
        model.openEventWindow(merchant)
        settle(model)
        click(model, "private")
        press(model, "event-window-ok")
        assertTrue(store.item(merchant)!!.isPrivate)
        assertEquals(merchant, model.selected?.id)
        assertTrue(model.calendarDays.flatMap { it.entries }.none { it.item == merchant })
    }

    @Test
    fun movingToTheNotebookItIsInWritesNothing() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        val before = store.item(id("Fence posts"))!!.changed
        clock.now += 1000
        click(model, "notebook-picker")
        click(model, "pick-new") // 15.9: New notebook... at the end of the dropdown
        node("move-new-notebook").performTextInput("fence")
        val appends = files.appends
        click(model, "move-new-ok")
        assertEquals(appends, files.appends)
        assertEquals(before, store.item(id("Fence posts"))!!.changed)
        assertNull(model.editError)
    }

    // From a note (Link, New stays on the hosted Notes editor; the contact window links existing items).
    @Test
    fun linkNewEventIsTodayInTheCalendar() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        click(model, "link-add") // 15.9: the strip's "+ Link" menu
        click(model, "link-new-Event")
        node("link-new-title").performTextInput("Meet Sam")
        node("link-new-start").performTextReplacement("15:45")
        click(model, "link-new-ok")
        val meet = store.item(id("Meet Sam"))!!
        assertEquals(DETAIL_TODAY, meet.startDate)
        assertEquals(15 * 60 + 45, meet.startTime)
        assertTrue(attached(id("Fence posts"), meet.id))
        assertEquals(Section.Calendar, model.section)
        assertEquals(meet.id, model.selected?.id)
    }

    // In the contact window's Links page: the link is part of the draft, saved on OK.
    @Test
    fun linkExistingSearchesByTabAndText() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        val sam = id("Sam Field")
        // Every fixture item was changed at the same moment: make "Plan the shed" the newest,
        // against the ID order a tie falls back to.
        clock.now += 1000
        assertTrue(store.saveItem(store.item(id("Plan the shed"))!!.apply { priority = 3 }))
        // The note the tidy split from it too.
        val shedNote = store.itemsWithRole(Role.NOTE).first { store.item(it)!!.title == "Plan the shed" }
        assertTrue(store.saveItem(store.item(shedNote)!!.apply { body += " Soon." }))
        click(model, "section-Contacts")
        onNodeWithTag("row-Sam Field").performMouseInput { doubleClick() }
        settle(model)
        press(model, "contact-page-5")
        click(model, "link-existing")
        // Notes first, newest changed first; not the contact itself.
        assertEquals(listOf("Plan the shed", "Fence posts"), model.linkHits.map { it.title })
        click(model, "link-tab-Tasks")
        assertEquals(listOf("Plan the shed", "Order gravel", "Measure the path"), model.linkHits.map { it.title })
        // Every word, in any order (PimStore::search).
        node("link-search").performTextInput("gravel order")
        settle(model)
        assertEquals(listOf("Order gravel"), model.linkHits.map { it.title })
        click(model, "hit-Order gravel")
        node("linked-Order gravel").assertIsDisplayed()
        assertFalse(attached(sam, id("Order gravel"))) // not before OK
        press(model, "contact-window-ok")
        assertTrue(attached(sam, id("Order gravel")))
        // Already linked: not offered again.
        onNodeWithTag("row-Sam Field").performMouseInput { doubleClick() }
        settle(model)
        press(model, "contact-page-5")
        node("linked-Order gravel").assertIsDisplayed()
        click(model, "link-existing")
        click(model, "link-tab-Tasks")
        assertFalse(model.linkHits.any { it.title == "Order gravel" })
    }

    // On the hosted Notes editor (the task window links and unlinks in its draft).
    @Test
    fun editLinkReplacesItAndRemoveLinkKeepsBothItems() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        show(model)
        open(model, Section.Notes, "Fence posts")
        val gravel = id("Order gravel")
        val fence = id("Fence posts")
        val path = id("Measure the path")
        assertTrue(attached(fence, gravel))
        // 15.9: Edit link is on the link chip's right-click menu.
        node("linked-Order gravel").performMouseInput { rightClick() }
        settle(model)
        onNodeWithText("Edit link\u2026").performClick()
        settle(model)
        // Edit link opens on the linked item's tab (Tasks).
        assertTrue(model.linkHits.any { it.title == "Measure the path" })
        click(model, "hit-Measure the path")
        assertTrue(attached(fence, path))
        assertFalse(attached(fence, gravel))
        click(model, "link-remove-Measure the path")
        assertFalse(attached(fence, path))
        assertNotNull(store.item(path)) // both items kept
        node("link-add").assertIsDisplayed()
    }

    @Test
    fun privateAndLinksOfARepeatingEventAreForEveryDate() = runSkikoComposeUiTest(size = DETAIL_WINDOW) {
        val model = basicModel()
        val series = Item(title = "Choir", roles = Role.EVENT).also { startEvent(it, 20270105, 19 * 60); it.repeatRule = "FREQ=WEEKLY" }
        assertTrue(store.createItem(series))
        show(model)
        click(model, "section-Calendar")
        model.openEventWindow(series.id, 20270112)
        settle(model)
        // Private belongs to every date: OK asks, and Only this date isn't offered.
        click(model, "private")
        press(model, "event-window-ok")
        assertFalse(store.item(series.id)!!.isPrivate)
        onNodeWithTag("scope-only").assertIsNotEnabled()
        press(model, "scope-all")
        assertTrue(store.item(series.id)!!.isPrivate)
        // Links belong to the series too: part of the draft, saved on OK for every date.
        model.openEventWindow(series.id, 20270112)
        settle(model)
        press(model, "event-page-2")
        click(model, "link-existing")
        click(model, "hit-Fence posts")
        assertFalse(attached(series.id, id("Fence posts")))
        press(model, "event-window-ok")
        onNodeWithTag("scope-only").assertIsNotEnabled()
        press(model, "scope-all")
        assertTrue(attached(series.id, id("Fence posts")))
    }
}
