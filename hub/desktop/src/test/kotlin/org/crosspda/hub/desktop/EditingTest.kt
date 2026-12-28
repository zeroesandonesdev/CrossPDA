package org.crosspda.hub.desktop

import androidx.compose.ui.test.onAllNodesWithTag
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.click
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.rightClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTextInputSelection
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.v2.runComposeUiTest
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.input.TextFieldValue
import org.crosspda.hub.store.Field
import org.crosspda.hub.store.FieldStamps
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.ItemTag
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.TYPE_ITEM
import org.crosspda.hub.store.WallClock
import org.crosspda.hub.sync.CONFLICTS_NOTEBOOK
import org.crosspda.hub.sync.HubSession
import org.crosspda.hub.sync.HubSync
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

private val EDIT_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

private object EditClock : WallClock {
    override fun nowMs() = 1_798_804_800_000
}

private const val TODAY = 20270105

/** Task 9.2: editing notes and tasks, through HubSync as the app does. */
@OptIn(ExperimentalTestApi::class)
class EditingTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private lateinit var dir: File
    private lateinit var store: PimStore
    private lateinit var sync: HubSync

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        folders.forEach { it.deleteRecursively() }
    }

    private fun openStore(): PimStore = PimStore(JvmFiles(), EditClock, SecureRandomSource, dir.path).also {
        assertNotEquals(Log.OpenStatus.Failed, it.open().log.status)
    }

    /** The `basic` fixture in a temp store folder, with a real HubSync, as the app opens it. */
    private fun basicModel(): AppModel {
        dir = Files.createTempDirectory("hub-edit").toFile().also { folders += it }
        EDIT_FIXTURES.resolve("logs/basic.log").copyTo(File(dir, "records-1.log"))
        store = openStore()
        val peers = SyncFile(JvmFiles(), dir.path, store.clock) { store.copyId }
        assertTrue(peers.open())
        sync = HubSync(store, peers) { TODAY }
        return AppModel(store, Any(), sync, today = { TODAY }, nowMs = { EditClock.nowMs() }).also { models += it }
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        model.awaitIdle()
        waitForIdle()
        model.awaitIdle()
        waitForIdle()
    }

    /** Lets the typing pause pass so the editor saves, then waits for the write. */
    private fun ComposeUiTest.afterPause(model: AppModel) {
        mainClock.advanceTimeBy(SAVE_DELAY_MS + 200)
        settle(model)
    }

    private fun id(title: String): RecordId = store.itemsWithRole(0xFF).first { store.item(it)!!.title == title }

    /** Tasks, then a double click on the task's row: its edit window opens (redesign group 5). */
    private fun ComposeUiTest.openTask(model: AppModel, title: String) {
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        onNodeWithTag("row-$title").performMouseInput { doubleClick() }
        settle(model)
        onNodeWithTag("task-window").assertIsDisplayed()
    }

    private fun ComposeUiTest.okTask(model: AppModel) {
        onNodeWithTag("task-window-ok").performClick()
        settle(model)
        onNodeWithTag("task-window").assertDoesNotExist()
    }

    private fun ComposeUiTest.open(model: AppModel, section: Section, title: String) {
        onNodeWithTag("section-${section.name}").performClick()
        settle(model)
        onNodeWithTag("row-$title").performClick()
        settle(model)
    }

    @Test
    fun editingTextAroundAttachmentLinksKeepsThem() = runComposeUiTest {
        val model = basicModel()
        // Joplin forms the device's Markdown parser knows (lib/PimUi/include/PimMarkdown.h), plus Markdown the editor doesn't style.
        val image = "![photo.jpg](:/0123456789abcdef0123456789abcdef)"
        val file = "[plan.pdf](:/fedcba9876543210fedcba9876543210)"
        val body = "Intro\n$image\nSee $file here.\n<u>kept</u> \\*not bold\\* | table |\n```\n**code**\n```"
        val note = Item(title = "Shed photos", body = body, roles = Role.NOTE)
        assertTrue(store.createItem(note))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Shed photos")

        // Type in the middle (after "Intro") and at the end.
        onNodeWithTag("body").performTextInputSelection(TextRange(5))
        onNodeWithTag("body").performTextInput(" and notes")
        onNodeWithTag("body").performTextInputSelection(TextRange(body.length + 10))
        onNodeWithTag("body").performTextInput("\nMore.")
        afterPause(model)

        val expected = "Intro and notes\n$image\nSee $file here.\n<u>kept</u> \\*not bold\\* | table |\n```\n**code**\n```\nMore."
        assertEquals(expected, store.item(note.id)!!.body)
        // The written entry reads back the same from disk, links byte for byte.
        val back = openStore().item(note.id)!!.body
        assertEquals(expected, back)
        assertTrue(back.encodeToByteArray().let { b -> image.encodeToByteArray().let { i -> b.toList().windowed(i.size).any { it == i.toList() } } })
        assertTrue(back.contains(file))
    }

    @Test
    fun anEditedRecordKeepsUnknownFieldsAndIsStamped() = runComposeUiTest {
        val model = basicModel()
        val unknown = Field(60, byteArrayOf(1, 2, 3))
        val note = Item(title = "Mystery", body = "Old", roles = Role.NOTE, unknown = mutableListOf(unknown))
        assertTrue(store.createItem(note))
        val before = store.log.find(note.id)!!.entry
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Mystery")
        onNodeWithTag("body").performTextInputSelection(TextRange(3))
        onNodeWithTag("body").performTextInput(" and new")
        afterPause(model)

        val e = store.log.find(note.id)!!.entry
        assertTrue(e.version > before.version)
        assertEquals(0, e.flags)
        val back = openStore().item(note.id)!!
        assertEquals("Old and new", back.body)
        assertEquals("Mystery", back.title)
        assertEquals(listOf(unknown), back.unknown)
        // Only the body changed at this version; the title keeps its old stamp.
        val stamps = FieldStamps.of(e)
        assertTrue(stamps.wasValid)
        assertEquals(e.version, stamps.body.version)
        assertEquals(FieldStamps.of(before).stampOf(ItemTag.TITLE, TYPE_ITEM), stamps.stampOf(ItemTag.TITLE, TYPE_ITEM))
        // An unchanged save writes nothing.
        val count = store.log.slots.size
        model.saveText(TextEdit(note.id, null, null, listOf(back.body), back.title, back.body, false, back.notebook)) {}
        model.awaitIdle()
        model.setPrivate(note.id, false)
        model.awaitIdle()
        assertEquals(count, store.log.slots.size)
    }

    @Test
    fun theTitleSavesAndANewNoteGoesInTheNotebookShown() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("notebook-Fence").performClick()
        settle(model)
        onNodeWithTag("new-item").performClick()
        settle(model)
        val created = assertNotNull(model.selected)
        onNodeWithTag("title").performTextInput("Gate hinges")
        afterPause(model)
        val saved = store.item(created.id)!!
        assertEquals("Gate hinges", saved.title)
        assertEquals("Fence", store.notebook(saved.notebook)!!.name)
        assertTrue(saved.has(Role.NOTE))
        assertEquals(listOf("Fence posts", "Gate hinges"), model.rows.map { it.title })

        // Move up puts it before "Fence posts" in the notebook's order.
        onNodeWithTag("note-more").performClick() // 15.9: Move up is in the strip's More menu
        settle(model)
        onNodeWithTag("note-up").performClick()
        settle(model)
        assertEquals(listOf("Gate hinges", "Fence posts"), model.rows.map { it.title })
    }

    @Test
    fun toolbarButtonsEditTheBody() = runComposeUiTest {
        val model = basicModel()
        assertTrue(store.createItem(Item(title = "Todo", body = "milk\neggs", roles = Role.NOTE)))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Todo")
        onNodeWithTag("body").performTextInputSelection(TextRange(0, 9))
        onNodeWithTag("tool-checkbox").performClick()
        afterPause(model)
        assertEquals("- [ ] milk\n- [ ] eggs", store.item(id("Todo"))!!.body)
        onNodeWithTag("body").performTextInputSelection(TextRange(6, 10))
        onNodeWithTag("tool-bold").performClick()
        afterPause(model)
        assertEquals("- [ ] **milk**\n- [ ] eggs", store.item(id("Todo"))!!.body)
    }

    // 16.2 review: the Bold tool button is clicked with the mouse while a word is selected in the note body, in
    // Classic and Native: the body keeps the focus and its selection (now the word inside the stars), so a second
    // click takes the stars off again rather than adding "****" at a collapsed caret.
    @Test
    fun theBoldToolKeepsTheBodySelection() {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runComposeUiTest {
                    val model = basicModel()
                    assertTrue(store.createItem(Item(title = "Shop", body = "milk eggs", roles = Role.NOTE)))
                    setContent { HubTheme(skin = skin) { HubApp(model) {} } }
                    settle(model)
                    open(model, Section.Notes, "Shop")
                    onNodeWithTag("body").performMouseInput { click() }
                    onNodeWithTag("body").performTextInputSelection(TextRange(0, 4))
                    waitForIdle()
                    onNodeWithTag("tool-bold").performMouseInput { click() }
                    waitForIdle()
                    onNodeWithTag("body").assertIsFocused()
                    assertEquals("**milk** eggs", onNodeWithTag("body").fetchSemanticsNode().config[SemanticsProperties.EditableText].text)
                    assertEquals(TextRange(2, 6), onNodeWithTag("body").fetchSemanticsNode().config[SemanticsProperties.TextSelectionRange])
                    onNodeWithTag("tool-bold").performMouseInput { click() }
                    afterPause(model)
                    assertEquals("milk eggs", store.item(id("Shop"))!!.body)
                    assertEquals(TextRange(0, 4), onNodeWithTag("body").fetchSemanticsNode().config[SemanticsProperties.TextSelectionRange])
                }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    @Test
    fun toolbarTextChanges() {
        assertEquals(TextFieldValue("a **b** c", TextRange(4, 5)), toggleBold(TextFieldValue("a b c", TextRange(2, 3))))
        assertEquals(TextFieldValue("a b c", TextRange(2, 3)), toggleBold(TextFieldValue("a **b** c", TextRange(4, 5))))
        assertEquals("ab****", toggleBold(TextFieldValue("ab", TextRange(2))).text)
        // A list line becomes a checkbox (not "- [ ] - x"), and back to plain when toggled again.
        val list = TextFieldValue("- x\ny", TextRange(0, 5))
        val box = toggleLinePrefix(list, "- [ ] ")
        assertEquals("- [ ] x\n- [ ] y", box.text)
        assertEquals("x\ny", toggleLinePrefix(box, "- [ ] ").text)
        // "- " doesn't count as already there on a checkbox line.
        assertEquals("- x", toggleLinePrefix(TextFieldValue("- [ ] x", TextRange(3)), "- ").text)
        assertEquals("# Title\nbody", toggleLinePrefix(TextFieldValue("Title\nbody", TextRange(2)), "# ").text)
        // Any heading level, a ticked checkbox, other bullets and numbers count as already there; indents stay.
        assertEquals("Title", toggleLinePrefix(TextFieldValue("## Title", TextRange(4)), "# ").text)
        assertEquals("done", toggleLinePrefix(TextFieldValue("- [x] done", TextRange(7)), "- [ ] ").text)
        assertEquals("  a", toggleLinePrefix(TextFieldValue("  * a", TextRange(4)), "- ").text)
        assertEquals("b", toggleLinePrefix(TextFieldValue("1. b", TextRange(3)), "- ").text)
        assertEquals("# a", toggleLinePrefix(TextFieldValue("- a", TextRange(2)), "# ").text)
        assertEquals("  - [ ] a", toggleLinePrefix(TextFieldValue("  1) a", TextRange(5)), "- [ ] ").text)
        // A selection ending just after a newline leaves the next line alone.
        assertEquals("- a\nb", toggleLinePrefix(TextFieldValue("a\nb", TextRange(0, 2)), "- ").text)
        // Styling never changes the text.
        val styled = styleMarkdown("# H\n**b** [l](:/0123) - [ ] c", androidx.compose.ui.graphics.Color.Blue, androidx.compose.ui.graphics.Color.Gray)
        assertEquals("# H\n**b** [l](:/0123) - [ ] c", styled.text)
        assertTrue(styled.spanStyles.isNotEmpty())
    }

    @Test
    fun tagsAreAddedAndRemoved() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        onNodeWithTag("tag-add").performClick() // 15.9: "+ Tag" opens the box
        settle(model)
        onNodeWithTag("tag-input").performTextInput("fencing")
        onNodeWithTag("tag-input").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        assertEquals(setOf("garden", "fencing"), store.tagsOf(note).map { store.tag(it)!!.name }.toSet())
        // If the strip's two lines are full, "+n more" shows the rest (since 16.8's review the notebook picker is only
        // as wide as its name, so here both tags may fit).
        if (onAllNodesWithTag("strip-more").fetchSemanticsNodes().isNotEmpty()) {
            onNodeWithTag("strip-more").performClick()
            settle(model)
        }
        onNodeWithTag("untag-garden").performClick()
        settle(model)
        assertEquals(listOf("fencing"), store.tagsOf(note).map { store.tag(it)!!.name })
    }

    // Moved to the task window (it edited the hosted Tasks editor, each field saved at once).
    @Test
    fun taskFieldsSave() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        openTask(model, "Order gravel")
        val task = id("Order gravel")
        val wasDone = store.item(task)!!.done
        val wasDue = store.item(task)!!.dueDate

        onNodeWithTag("priority-2").performClick()
        onNodeWithTag("task-due").performTextReplacement("2027-02-03")
        waitForIdle()
        assertEquals(wasDue, store.item(task)!!.dueDate) // nothing before OK
        okTask(model)
        assertEquals(2, store.item(task)!!.priority)
        assertEquals(20270203, store.item(task)!!.dueDate)

        openTask(model, "Order gravel")
        onNodeWithTag("due-tomorrow").performClick()
        okTask(model)
        assertEquals(20270106, store.item(task)!!.dueDate)

        // Done last: a done task leaves the Open list.
        openTask(model, "Order gravel")
        onNodeWithTag("due-none").performClick()
        onNodeWithTag("task-done").performClick()
        okTask(model)
        assertNull(store.item(task)!!.dueDate)
        assertEquals(!wasDone, store.item(task)!!.done)
        assertEquals(if (wasDone) null else EditClock.nowMs(), store.item(task)!!.completedAt)
    }

    @Test
    fun aRepeatingTaskIsDoneForItsNextDate() = runComposeUiTest {
        val model = basicModel()
        val bins = Item(title = "Bins", roles = Role.TASK, dueDate = 20270105, repeatRule = "FREQ=WEEKLY;BYDAY=TU")
        assertTrue(store.createItem(bins))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        openTask(model, "Bins")
        onNodeWithTag("task-done").performClick()
        okTask(model)
        val after = store.item(bins.id)!!
        assertEquals(20270105, after.lastHandled)
        assertFalse(after.done)
        assertEquals(20270112, model.nextDue)
        // The table's box ticks the date its row shows, the next one now.
        onNodeWithTag("task-check-Bins").performClick()
        settle(model)
        assertEquals(20270112, store.item(bins.id)!!.lastHandled)
        assertFalse(store.item(bins.id)!!.done)
    }

    // New subtask is on the table's menu; the subtask is ticked in the table. (Remove from parent went with
    // the hosted editor: the windows have no such action.)
    @Test
    fun subtasksAreAddedAndTicked() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        val parent = id("Order gravel")
        // Review L8: a new subtask is a draft until OK; Cancel leaves nothing.
        val tasks = store.itemsWithRole(Role.TASK).size
        onNodeWithTag("row-Order gravel").performMouseInput { rightClick() }
        waitForIdle()
        onNodeWithTag("tasks-menu-New subtask").performClick()
        settle(model)
        onNodeWithTag("task-window").assertIsDisplayed()
        assertEquals(tasks, store.itemsWithRole(Role.TASK).size)
        onNodeWithTag("task-window-cancel").performClick()
        settle(model)
        assertEquals(tasks, store.itemsWithRole(Role.TASK).size)
        assertEquals(null, model.itemWindow)

        onNodeWithTag("row-Order gravel").performMouseInput { rightClick() }
        waitForIdle()
        onNodeWithTag("tasks-menu-New subtask").performClick()
        settle(model)
        onNodeWithTag("task-title").performTextReplacement("Buy sand")
        okTask(model)
        val child = store.subtasks(parent).single { store.item(it)!!.title == "Buy sand" }
        assertEquals(store.notebookOf(store.item(parent)!!), store.item(child)!!.notebook)

        onNodeWithTag("task-check-Buy sand").performClick()
        settle(model)
        assertTrue(store.item(child)!!.done)

        // Review M3: Remove from parent is part of the draft, saved on OK.
        onNodeWithTag("task-show-1").performClick() // All: the done subtask is listed
        settle(model)
        onNodeWithTag("row-Buy sand").performMouseInput { doubleClick() }
        settle(model)
        onNodeWithTag("parent-remove").performClick()
        waitForIdle()
        onNodeWithTag("parent-removed").assertIsDisplayed()
        assertTrue(child in store.subtasks(parent)) // nothing before OK
        okTask(model)
        assertFalse(child in store.subtasks(parent))
        assertTrue(store.parentOf(child).isZero)
    }

    @Test
    fun notebooksAreMadeRenamedMovedAndDeleted() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("notebook-new").performClick()
        waitForIdle()
        onNodeWithTag("notebook-name").performTextInput("Orchard")
        onNodeWithTag("notebook-ok").performClick()
        settle(model)
        assertTrue(model.notebooks.any { it.name == "Orchard" })

        onNodeWithTag("notebook-Orchard").performClick()
        settle(model)
        onNodeWithTag("notebook-rename").performClick()
        waitForIdle()
        onNodeWithTag("notebook-name").performTextReplacement("Allotment")
        onNodeWithTag("notebook-name").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        val top = model.notebooks.filter { it.depth == 0 }.map { it.name }
        assertEquals("Allotment", top.last())

        onNodeWithTag("notebook-up").performClick()
        settle(model)
        val moved = model.notebooks.filter { it.depth == 0 }.map { it.name }
        assertEquals("Allotment", moved[moved.size - 2])

        onNodeWithTag("notebook-delete").performClick()
        settle(model)
        assertFalse(model.notebooks.any { it.name == "Allotment" })
        assertNull(model.notebook)
    }

    @Test
    fun aNoteMovesToAnotherNotebook() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        onNodeWithTag("notebook-picker").performClick()
        waitForIdle()
        val other = model.notebooks.first { it.name != "Fence" && it.depth == 0 }
        onNodeWithTag("pick-${other.name}").performClick()
        settle(model)
        assertEquals(other.id, store.item(id("Fence posts"))!!.notebook)
    }

    @Test
    fun nothingIsEditedWhileASyncRuns() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        val count = store.itemsWithRole(0xFF).size
        model.syncRunning = true
        waitForIdle()
        onNodeWithTag("new-item").performClick()
        settle(model)
        assertEquals(count, store.itemsWithRole(0xFF).size)
    }

    /** A sync's write, as a session's merge would make it (the test thread stands in for the session). */
    private fun syncWrites(model: AppModel, id: RecordId, change: (Item) -> Unit) {
        model.awaitIdle()
        val item = store.item(id)!!
        change(item)
        assertTrue(store.saveItem(item))
    }

    @Test
    fun aSyncedBodyIsKeptWhenOnlyTheTitleWasTyped() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        onNodeWithTag("title").performTextInputSelection(TextRange(11))
        onNodeWithTag("title").performTextInput(" and rails")
        // Before the typing pause ends, a sync brings a body edit from the device; the window hasn't reloaded yet.
        syncWrites(model, note) { it.body = "Need 14 posts." }
        afterPause(model)
        val saved = store.item(note)!!
        assertEquals("Fence posts and rails", saved.title)
        assertEquals("Need 14 posts.", saved.body)
        // The reload after the session shows the synced body in the editor.
        model.reload()
        settle(model)
        onNodeWithTag("body").assertTextEquals("Need 14 posts.")
    }

    @Test
    fun theSameFieldChangedOnBothSidesMakesAConflictNote() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("Typed here. ")
        syncWrites(model, note) { it.body = "Synced text." }
        afterPause(model)
        assertEquals("Synced text.", store.item(note)!!.body)
        val conflicts = store.itemsWithRole(Role.NOTE).mapNotNull { store.item(it) }.filter { it.notebook == CONFLICTS_NOTEBOOK }
        val c = conflicts.single()
        assertEquals("Fence posts (conflict, 2027-01-05)", c.title)
        assertEquals("Typed here. Need 12 posts.\nTreated, 2.4 m.", c.body)
        onNodeWithTag("body").assertTextEquals("Synced text.")
        onNodeWithTag("edit-notice").assertExists()
        // 16.3: the Notes pane's notice is the same message bar as the other screens'; OK dismisses it.
        onNodeWithTag("edit-notice-bar").assertExists()
        onNodeWithTag("notice-ok").performClick()
        settle(model)
        onNodeWithTag("edit-notice-bar").assertDoesNotExist()
    }

    @Test
    fun aSaveDuringASessionIsAppliedAfterItEndsAndShown() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("Queued. ")
        // A session starts before the pause ends (HubSync.begin/end are internal to the shared module).
        val session = sync.session(RecordId.random(org.crosspda.hub.store.SecureRandomSource))
        val begin = HubSync::class.java.getMethod("begin\$crosspda_hub_shared", HubSession::class.java)
        val end = HubSync::class.java.getMethod("end\$crosspda_hub_shared", HubSession::class.java)
        assertEquals(true, begin.invoke(sync, session))
        afterPause(model)
        assertEquals("Need 12 posts.\nTreated, 2.4 m.", store.item(note)!!.body)
        assertTrue(sync.busy)
        end.invoke(sync, session)
        assertFalse(sync.busy)
        assertEquals("Queued. Need 12 posts.\nTreated, 2.4 m.", store.item(note)!!.body)
        model.reload() // as SessionDone does
        settle(model)
        onNodeWithTag("body").assertTextEquals("Queued. Need 12 posts.\nTreated, 2.4 m.")
        assertNull(model.editError)
    }

    @Test
    fun typingIsSavedWhenTheItemIsLeft() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("Left at once. ")
        // No pause: switching to Tasks disposes the editor, which saves.
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        assertEquals("Left at once. Need 12 posts.\nTreated, 2.4 m.", store.item(note)!!.body)
    }

    @Test
    fun typingIntoANoteASyncDeletedBecomesANewNote() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("Still typing. ")
        model.awaitIdle()
        assertTrue(store.deleteItem(note))
        model.reload() // the session's reload drops the selection and the editor saves as it goes
        settle(model)
        afterPause(model)
        val made = store.itemsWithRole(Role.NOTE).mapNotNull { store.item(it) }.single { it.body.startsWith("Still typing. ") }
        assertEquals("Fence posts", made.title)
        assertEquals("Fence", store.notebook(made.notebook)!!.name)
        assertFalse(made.isPrivate)
        assertEquals(made.id, model.selected?.id)
        assertNotNull(model.editNotice)
    }

    /**
     * The cause of this class's isolated-run flake (2026-12-26): a read the
     * model published while the window was first being composed was dropped by
     * Compose, and the window's own first read published equal values, which
     * changed nothing. Here the publish is forced into the first composition.
     */
    @Test
    fun aReadPublishedDuringTheFirstCompositionIsShown() = runComposeUiTest {
        val model = basicModel()
        val nb = store.createNotebook("Orchard")!!
        Item(title = "Apples", roles = Role.NOTE, notebook = nb).also { assertTrue(store.createItem(it)) }
        var first = true
        setContent {
            if (first) {
                first = false
                model.reload()
                model.awaitIdle()
            }
            HubTheme { HubApp(model) {} }
        }
        settle(model)
        onNodeWithTag("notebook-Orchard").performClick()
        settle(model)
        onNodeWithTag("row-Apples").assertIsDisplayed()
    }

    @Test
    fun moveUpSkipsAHiddenPrivateNote() = runComposeUiTest {
        val model = basicModel()
        val nb = store.createNotebook("Orchard")!!
        val a = Item(title = "Apples", roles = Role.NOTE, notebook = nb).also { assertTrue(store.createItem(it)) }
        Item(title = "Secret", roles = Role.NOTE, notebook = nb, isPrivate = true).also { assertTrue(store.createItem(it)) }
        val b = Item(title = "Bees", roles = Role.NOTE, notebook = nb).also { assertTrue(store.createItem(it)) }
        assertTrue(store.setPin(ByteArray(32) { 7 })) // with a PIN set, private items are hidden
        model.reload()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("notebook-Orchard").performClick()
        settle(model)
        assertEquals(listOf("Apples", "Bees"), model.rows.map { it.title })
        onNodeWithTag("row-Bees").performClick()
        settle(model)
        onNodeWithTag("note-more").performClick() // 15.9: Move up is in the strip's More menu
        settle(model)
        onNodeWithTag("note-up").performClick()
        settle(model)
        assertEquals(listOf("Bees", "Apples"), model.rows.map { it.title })
        assertEquals(listOf(b.id, a.id), store.notesInNotebook(nb))
    }

    @Test
    fun aMissedDateIsDoneOrSkippedFirst() = runComposeUiTest {
        val model = basicModel()
        // Tuesdays; 2026-12-29 was missed and today (2027-01-05) is the next.
        val bins = Item(title = "Bins", roles = Role.TASK, dueDate = 20261222, repeatRule = "FREQ=WEEKLY;BYDAY=TU", lastHandled = 20261222)
        assertTrue(store.createItem(bins))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        openTask(model, "Bins")
        onNodeWithTag("task-done").assertTextEquals("Done for 2026-12-29")
        onNodeWithTag("task-skip").performClick()
        okTask(model)
        assertEquals(20261229, store.item(bins.id)!!.lastHandled)
        assertNull(store.item(bins.id)!!.completedAt)
        openTask(model, "Bins")
        onNodeWithTag("task-done").assertTextEquals("Done for 2027-01-05")
        onNodeWithTag("task-done").performClick()
        okTask(model)
        assertEquals(20270105, store.item(bins.id)!!.lastHandled)
        assertFalse(store.item(bins.id)!!.done)
    }

    @Test
    fun anEndedSeriesIsNeverMarkedDone() = runComposeUiTest {
        val model = basicModel()
        val once = Item(title = "Once", roles = Role.TASK, dueDate = 20261201, repeatRule = "FREQ=WEEKLY;UNTIL=20261201", lastHandled = 20261201)
        assertTrue(store.createItem(once))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        model.openWindow(once.id, WindowKind.Task)
        settle(model)
        // No date left to tick: the window offers none.
        onNodeWithTag("task-window").assertIsDisplayed()
        onNodeWithTag("task-done").assertDoesNotExist()
        onNodeWithTag("task-window-cancel").performClick()
        settle(model)
        model.toggleDone(once.id, true)
        model.markDone(listOf(TaskTick(once.id, null)))
        model.awaitIdle()
        assertFalse(store.item(once.id)!!.done)
    }

    private fun privateNote(model: AppModel, title: String): Item {
        // No PIN is set, so private items are shown, as on the device.
        val nb = store.createNotebook("Diary")!!
        val note = Item(title = title, body = "Private.", roles = Role.NOTE, notebook = nb, isPrivate = true)
        assertTrue(store.createItem(note))
        model.reload()
        return note
    }

    @Test
    fun typingIntoAPrivateNoteASyncTrashedStaysPrivate() = runComposeUiTest {
        val model = basicModel()
        val note = privateNote(model, "Secret plan")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Secret plan")
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("More. ")
        model.awaitIdle()
        assertTrue(store.trashItem(note.id))
        model.reload()
        settle(model)
        afterPause(model)
        val made = store.itemsWithRole(Role.NOTE).mapNotNull { store.item(it) }.single { it.body == "More. Private." }
        assertTrue(made.isPrivate)
        assertEquals("Diary", store.notebook(made.notebook)!!.name)
    }

    @Test
    fun typingIntoAPrivateNoteASyncDeletedStaysPrivate() = runComposeUiTest {
        val model = basicModel()
        val note = privateNote(model, "Secret plan")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Secret plan")
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("More. ")
        model.awaitIdle()
        assertTrue(store.deleteItem(note.id))
        model.reload()
        settle(model)
        afterPause(model)
        val made = store.itemsWithRole(Role.NOTE).mapNotNull { store.item(it) }.filter { it.body == "More. Private." }
        assertEquals(1, made.size) // never two notes from one deleted item
        assertTrue(made.single().isPrivate)
        assertEquals("Diary", store.notebook(made.single().notebook)!!.name)
    }

    @Test
    fun aTypedTitleWinsOverASyncedOneWithoutAConflictNote() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        onNodeWithTag("title").performTextInputSelection(TextRange(11))
        onNodeWithTag("title").performTextInput(" (oak)")
        syncWrites(model, note) { it.title = "Fence posts (pine)" }
        afterPause(model)
        assertEquals("Fence posts (oak)", store.item(note)!!.title)
        assertTrue(store.itemsInNotebook(CONFLICTS_NOTEBOOK, Role.NOTE, onlyThis = true).isEmpty())
        assertNull(model.editNotice)
    }

    private fun beginSession(): Pair<() -> Unit, () -> Unit> {
        val session = sync.session(RecordId.random(org.crosspda.hub.store.SecureRandomSource))
        val begin = HubSync::class.java.getMethod("begin\$crosspda_hub_shared", HubSession::class.java)
        val end = HubSync::class.java.getMethod("end\$crosspda_hub_shared", HubSession::class.java)
        return { assertEquals(true, begin.invoke(sync, session)) } to { end.invoke(sync, session) }
    }

    @Test
    fun aBodyConflictQueuedBehindASessionMakesANote() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        val (begin, end) = beginSession()
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("Mine. ")
        begin()
        syncWrites(model, note) { it.body = "From the device." } // the session's merge
        afterPause(model) // the save is queued
        assertEquals("From the device.", store.item(note)!!.body)
        end()
        model.reload()
        settle(model)
        assertEquals("From the device.", store.item(note)!!.body)
        val c = store.itemsInNotebook(CONFLICTS_NOTEBOOK, Role.NOTE, onlyThis = true).map { store.item(it)!! }.single()
        assertEquals("Mine. Need 12 posts.\nTreated, 2.4 m.", c.body)
        onNodeWithTag("body").assertTextEquals("From the device.")
    }

    @Test
    fun typingAfterAConflictingSaveWasSentNeverOverwritesTheSyncedBody() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        val (begin, end) = beginSession()
        begin()
        syncWrites(model, note) { it.body = "From the device." }
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("A. ")
        afterPause(model) // save 1 queued behind the session
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("B. ") // typed after save 1 was sent
        end() // save 1 lands as a conflict while the field holds more
        settle(model)
        afterPause(model) // save 2
        assertEquals("From the device.", store.item(note)!!.body)
        // One note for this draft, updated with the fuller text.
        val bodies = store.itemsInNotebook(CONFLICTS_NOTEBOOK, Role.NOTE, onlyThis = true).map { store.item(it)!!.body }
        assertEquals(listOf("B. A. Need 12 posts.\nTreated, 2.4 m."), bodies)
        onNodeWithTag("body").assertTextEquals("From the device.")
    }

    @Test
    fun aSaveResultComesAfterTheWindowHasTheNewText() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = store.item(id("Fence posts"))!!
        // The worker runs the save, then a publish, then hands over the result, in that order every time,
        // so the result always finds the window holding the new text (before, it came first).
        var seen: String? = null
        val gate = java.util.concurrent.CountDownLatch(1)
        model.saveText(TextEdit(note.id, "Fence posts!", null, listOf(note.body), "Fence posts!", note.body, false, note.notebook)) {
            seen = model.selected?.title
            gate.countDown()
        }
        gate.await()
        assertEquals("Fence posts!", seen)
        settle(model)
        onNodeWithTag("title").assertTextEquals("Fence posts!")
    }

    @Test
    fun aQueuedTickDoesNotUndoADeviceTick() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        val task = id("Order gravel")
        val wasDone = store.item(task)!!.done
        val (begin, end) = beginSession()
        begin()
        onNodeWithTag("task-check-Order gravel").performClick() // asks for !wasDone, queued
        settle(model)
        syncWrites(model, task) { org.crosspda.hub.store.setDone(it, !wasDone, EditClock.nowMs()) } // the device did the same
        end()
        settle(model)
        assertEquals(!wasDone, store.item(task)!!.done)
    }

    @Test
    fun aHalfTypedDueDateIsKeptWhenASyncChangesIt() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        openTask(model, "Order gravel")
        val task = id("Order gravel")
        onNodeWithTag("task-due").performTextReplacement("2027-0")
        syncWrites(model, task) { it.dueDate = 20270301 }
        model.reload()
        settle(model)
        onNodeWithTag("task-due").assertTextEquals("2027-0")
        // OK with half a date is refused before anything is written.
        onNodeWithTag("task-window-ok").performClick()
        settle(model)
        onNodeWithTag("task-problem").assertIsDisplayed()
        assertEquals(20270301, store.item(task)!!.dueDate)
    }

    @Test
    fun twoSavesQueuedForADeletedItemMakeOneNote() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val note = id("Fence posts")
        val (begin, end) = beginSession()
        begin()
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("One. ")
        afterPause(model) // save 1 queued
        onNodeWithTag("body").performTextInputSelection(TextRange(0))
        onNodeWithTag("body").performTextInput("Two. ")
        afterPause(model) // save 2 queued
        model.awaitIdle()
        assertTrue(store.deleteItem(note)) // the session's merge deletes it
        end()
        settle(model)
        val made = store.itemsWithRole(Role.NOTE).mapNotNull { store.item(it) }.filter { it.body.endsWith("Need 12 posts.\nTreated, 2.4 m.") }
        assertEquals(listOf("Two. One. Need 12 posts.\nTreated, 2.4 m."), made.map { it.body })
    }

    @Test
    fun theDueBoxShowsASetDateAsWrittenThenFollowsASync() = runComposeUiTest {
        val model = basicModel()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        openTask(model, "Order gravel")
        val task = id("Order gravel")
        onNodeWithTag("task-due").performTextReplacement("2027-2-3")
        okTask(model)
        assertEquals(20270203, store.item(task)!!.dueDate)
        openTask(model, "Order gravel")
        onNodeWithTag("task-due").assertTextEquals("2027-02-03")
        onNodeWithTag("task-window-cancel").performClick()
        settle(model)
        syncWrites(model, task) { it.dueDate = 20270301 }
        model.reload()
        settle(model)
        openTask(model, "Order gravel")
        onNodeWithTag("task-due").assertTextEquals("2027-03-01")
    }
}
