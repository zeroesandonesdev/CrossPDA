package org.crosspda.hub.desktop

import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.graphics.toPixelMap
import org.crosspda.hub.desktop.ui.components.accentFillFor
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.getUnclippedBoundsInRoot
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.contrastRatio
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.rightClick
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.test.withKeyDown
import androidx.compose.ui.text.font.FontWeight
import org.crosspda.hub.desktop.ui.components.DOUBLE_CLICK_MS
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.WallClock
import org.crosspda.hub.sync.CONFLICTS_NOTEBOOK
import org.crosspda.hub.sync.HubSync
import java.io.File
import java.nio.file.Files
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertTrue

private val NOTE_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

private class NoteClock(var now: Long = 1_798_804_800_000) : WallClock {
    override fun nowMs() = now
}

private const val NOTE_TODAY = 20270105
private val NOTE_WINDOW = Size(1200f, 760f)

private const val KITCHEN = "# Jobs\n- [ ] Replace the tap washer\n- [x] Fix the cupboard hinge\n" +
    "Ring the plumber about the **boiler** before the new year.\n[boiler-manual.pdf](:/0123456789abcdef0123456789abcdef)"

/** Redesign group 7 (design D9): the notebook tree, the note list and the note pane with View | Edit. */
@OptIn(ExperimentalTestApi::class)
class NotesTest {
    private val folders = ArrayList<File>()
    private val closing = ArrayList<AutoCloseable>()
    private lateinit var dir: File
    private lateinit var store: PimStore
    private val clock = NoteClock()

    @AfterTest
    fun cleanUp() {
        closing.forEach { if (it is AppModel) closeModel(it) else it.close() }
        folders.forEach { it.deleteRecursively() }
    }

    /** The `basic` fixture (Inbox, Garden > Fence) plus a Kitchen note in Garden, with a real HubSync. */
    private fun model(): AppModel {
        dir = Files.createTempDirectory("hub-notes").toFile().also { folders += it }
        NOTE_FIXTURES.resolve("logs/basic.log").copyTo(File(dir, "records-1.log"))
        store = PimStore(JvmFiles(), clock, SecureRandomSource, dir.path).also { assertNotEquals(Log.OpenStatus.Failed, it.open().log.status) }
        assertTrue(store.createItem(Item(title = "Kitchen fixes", body = KITCHEN, roles = Role.NOTE, notebook = nb("Garden"))))
        val peers = SyncFile(JvmFiles(), dir.path, store.clock) { store.copyId }
        assertTrue(peers.open())
        val sync = HubSync(store, peers) { NOTE_TODAY }
        return AppModel(store, Any(), sync, today = { NOTE_TODAY }, nowMs = { clock.now }).also { closing += it }
    }

    private fun nb(name: String): RecordId = store.childNotebooks(RecordId.ZERO).flatMap { listOf(it) + store.childNotebooks(it) }
        .first { store.notebook(it)!!.name == name }

    private fun id(title: String): RecordId = store.itemsWithRole(0xFF).first { store.item(it)!!.title == title }

    private fun ComposeUiTest.settle(model: AppModel) {
        model.awaitIdle()
        waitForIdle()
        model.awaitIdle()
        waitForIdle()
    }

    private fun ComposeUiTest.click(model: AppModel, tag: String) {
        onNodeWithTag(tag).performClick()
        settle(model)
    }

    private fun ComposeUiTest.show(model: AppModel, opts: AppOptions = AppOptions(null).also { closing += it }) {
        setContent { HubTheme { HubApp(model, options = opts) {} } }
        settle(model)
        click(model, "section-Notes")
    }

    /** The text a rendered line shows. */
    private fun ComposeUiTest.shown(tag: String) = onNodeWithTag(tag).fetchSemanticsNode().config.getOrNull(SemanticsProperties.Text)!!.single()

    // 16.8 review: New note is a plain button, as the mock-up (it was the accent one), in Classic and Native.
    @Test
    fun newNoteIsAPlainButton() {
        for (skin in listOf(LightSkin, NativeLightSkin)) runSkikoComposeUiTest(size = NOTE_WINDOW) {
            val model = model()
            setContent { HubTheme(skin = skin) { HubApp(model, options = AppOptions(null).also { closing += it }) {} } }
            settle(model)
            click(model, "section-Notes")
            val inside = onNodeWithTag("new-item").captureToImage().toPixelMap().let { m -> m[m.width / 2, 3] }
            assertNotEquals(skin.colors.accent, inside, "${skin.style}")
            assertNotEquals(accentFillFor(skin.colors), inside, "${skin.style}")
        }
    }

    @Test
    fun aNoteOpensInEditAndCtrlESwitchesToTheRenderedView() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        show(model)
        click(model, "row-Kitchen fixes")
        // Scenario "Opens in Edit".
        onNodeWithTag("note-mode-1").assertIsSelected()
        onNodeWithTag("body").assertIsDisplayed()
        onNodeWithTag("item-list").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.E) } }
        settle(model)
        onNodeWithTag("note-mode-0").assertIsSelected()
        onNodeWithTag("note-view").assertIsDisplayed()
        assertEquals(0, onAllBody())
        // Another note opens in Edit again.
        click(model, "row-Fence posts")
        onNodeWithTag("note-mode-1").assertIsSelected()
        // Ctrl+E while typing in the body switches too.
        onNodeWithTag("body").performClick()
        onNodeWithTag("body").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.E) } }
        settle(model)
        onNodeWithTag("note-mode-0").assertIsSelected()
    }

    private fun ComposeUiTest.onAllBody() = onAllNodes(androidx.compose.ui.test.hasTestTag("body")).fetchSemanticsNodes().size

    @Test
    fun theViewRendersTheDevicesMarkdown() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        show(model)
        click(model, "row-Kitchen fixes")
        click(model, "note-mode-0")
        // Scenario "Rendered view": boiler in bold without the asterisks.
        val line = shown("note-view-3")
        assertEquals("Ring the plumber about the boiler before the new year.", line.text)
        val at = line.text.indexOf("boiler")
        assertTrue(line.spanStyles.any { it.item.fontWeight == FontWeight.Bold && it.start == at && it.end == at + 6 })
        assertEquals("Jobs", shown("note-view-0").text)
        assertEquals("Replace the tap washer", shown("note-view-1").text)
        // The attachment lives on the device's card: its name only.
        assertEquals("\uD83D\uDCCE boiler-manual.pdf", shown("note-view-4").text)
        // Double-clicking the text goes to Edit.
        onNodeWithTag("note-view-3").performMouseInput { doubleClick() }
        settle(model)
        onNodeWithTag("note-mode-1").assertIsSelected()
    }

    @Test
    fun aCheckboxTickedInViewIsSavedAtOnce() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        show(model)
        click(model, "row-Kitchen fixes")
        click(model, "note-mode-0")
        click(model, "note-view-check-1")
        // Scenario "Ticking a checkbox in View": saved without waiting for a typing pause, only the mark changed.
        assertEquals(KITCHEN.replaceFirst("- [ ] Replace", "- [x] Replace"), store.item(id("Kitchen fixes"))!!.body)
        click(model, "note-view-check-2")
        assertEquals(KITCHEN.replaceFirst("- [ ] Replace", "- [x] Replace").replaceFirst("- [x] Fix", "- [ ] Fix"), store.item(id("Kitchen fixes"))!!.body)
    }

    @Test
    fun aTickOverASyncedBodyFollowsTheConflictRule() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        show(model)
        click(model, "row-Kitchen fixes")
        click(model, "note-mode-0")
        // A sync brings a body edit from the device; the window hasn't reloaded yet.
        model.awaitIdle()
        val note = store.item(id("Kitchen fixes"))!!
        val synced = KITCHEN + "\nCall Tuesday."
        note.body = synced
        assertTrue(store.saveItem(note))
        click(model, "note-view-check-1")
        // The synced text stays; the ticked text goes into a conflict note (hub-sync D7).
        assertEquals(synced, store.item(note.id)!!.body)
        val conflict = store.itemsWithRole(Role.NOTE).mapNotNull { store.item(it) }.single { it.notebook == CONFLICTS_NOTEBOOK }
        assertEquals(KITCHEN.replaceFirst("- [ ] Replace", "- [x] Replace"), conflict.body)
    }

    @Test
    fun theTreeNestsNotebooksAndANotebookListsTheNotesBelowIt() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        val opts = AppOptions(null).also { closing += it }
        show(model, opts)
        onNodeWithTag("notebook-all").assertIsDisplayed()
        click(model, "notebook-Garden")
        // Garden's own note first, then Fence's.
        assertEquals(listOf("Kitchen fixes", "Fence posts"), model.rows.map { it.title })
        click(model, "notebook-Fence")
        assertEquals(listOf("Fence posts"), model.rows.map { it.title })
        // Collapsing Garden hides Fence and is kept in the options.
        click(model, "notebook-Garden-toggle")
        onNodeWithTag("notebook-Fence").assertDoesNotExist()
        assertEquals(setOf(nb("Garden").toString()), opts.settings.collapsedNotebooks)
        click(model, "notebook-Garden-toggle")
        onNodeWithTag("notebook-Fence").assertIsDisplayed()
        assertTrue(opts.settings.collapsedNotebooks.isEmpty())
    }

    @Test
    fun theMenuMakesMovesAndRefusesToDeleteANotebookWithNotes() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        show(model)
        onNodeWithTag("notebook-Inbox").performMouseInput { rightClick() }
        settle(model)
        click(model, "notebook-menu-New notebook inside")
        onNodeWithTag("notebook-name").performTextInput("Receipts")
        click(model, "notebook-ok")
        val receipts = store.childNotebooks(nb("Inbox")).single()
        assertEquals("Receipts", store.notebook(receipts)!!.name)
        // Move Receipts under Garden.
        onNodeWithTag("notebook-Receipts").performMouseInput { rightClick() }
        settle(model)
        click(model, "notebook-menu-Move")
        // Not under itself.
        onNodeWithTag("move-to-Receipts").assertDoesNotExist()
        click(model, "move-to-Garden")
        assertEquals(nb("Garden"), store.notebook(receipts)!!.parent)
        // Garden holds notes and notebooks: refused, with the device's rule said.
        onNodeWithTag("notebook-Garden").performMouseInput { rightClick() }
        settle(model)
        click(model, "notebook-menu-Delete")
        onNodeWithTag("notebook-delete-refused").assertIsDisplayed()
        assertTrue(store.notebook(nb("Garden")) != null)
        // An empty one goes.
        onNodeWithTag("notebook-Receipts").performMouseInput { rightClick() }
        settle(model)
        click(model, "notebook-menu-Delete")
        assertTrue(store.notebook(receipts) == null)
    }

    /** Drags the list row [from] onto the node [to] (window coordinates through the root). */
    private fun ComposeUiTest.drag(model: AppModel, from: String, to: String) {
        val src = onNodeWithTag(from).fetchSemanticsNode().boundsInRoot
        val dst = onNodeWithTag(to).fetchSemanticsNode().boundsInRoot
        onNodeWithTag(from).performMouseInput {
            val start = Offset(10f, src.height / 2)
            // Not a double click with the last press on this row.
            advanceEventTime(DOUBLE_CLICK_MS + 50)
            moveTo(start)
            press()
            moveTo(start + Offset(0f, 12f))
            moveTo(Offset(dst.left - src.left + 20f, dst.center.y - src.top))
            release()
        }
        settle(model)
    }

    @Test
    fun aNoteDraggedOntoANotebookMovesThere() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        show(model)
        click(model, "notebook-Garden")
        drag(model, "row-Kitchen fixes", "notebook-Inbox")
        assertEquals(nb("Inbox"), store.item(id("Kitchen fixes"))!!.notebook)
        assertEquals(listOf("Fence posts"), model.rows.map { it.title })
    }

    @Test
    fun dragInTheListSetsTheNotebooksOrder() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        val garden = nb("Garden")
        assertTrue(store.createItem(Item(title = "Seeds", roles = Role.NOTE, notebook = garden)))
        assertTrue(store.createItem(Item(title = "Tools", roles = Role.NOTE, notebook = garden)))
        show(model)
        click(model, "notebook-Garden")
        assertEquals(listOf("Kitchen fixes", "Seeds", "Tools", "Fence posts"), model.rows.map { it.title })
        drag(model, "row-Tools", "row-Kitchen fixes")
        assertEquals(listOf("Tools", "Kitchen fixes", "Seeds"), store.notesInNotebook(garden).map { store.item(it)!!.title })
        // Dropped on a note below, it goes after it.
        drag(model, "row-Tools", "row-Seeds")
        assertEquals(listOf("Kitchen fixes", "Seeds", "Tools"), store.notesInNotebook(garden).map { store.item(it)!!.title })
        // Onto a note in another notebook (Fence, listed under Garden): nothing changes.
        drag(model, "row-Tools", "row-Fence posts")
        assertEquals(garden, store.item(id("Tools"))!!.notebook)
        assertEquals(listOf("Kitchen fixes", "Seeds", "Tools"), store.notesInNotebook(garden).map { store.item(it)!!.title })
    }

    @Test
    fun lookUpSearchesTheNotebookShownAndHeadersSort() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        show(model)
        click(model, "notebook-Fence")
        onNodeWithTag("note-lookup").performTextInput("boiler")
        settle(model)
        assertTrue(model.rows.isEmpty())
        click(model, "notebook-all")
        assertEquals(listOf("Kitchen fixes"), model.rows.map { it.title })
        onNodeWithTag("note-lookup").performTextReplacement("")
        settle(model)
        assertEquals(3, model.rows.size)
        // Title header: A to Z, then Z to A; "Notebook order" goes back.
        click(model, "item-list-head-0")
        assertEquals(listOf("Fence posts", "Kitchen fixes", "Plan the shed"), shownOrder())
        click(model, "item-list-head-0")
        assertEquals(listOf("Plan the shed", "Kitchen fixes", "Fence posts"), shownOrder())
        click(model, "note-order")
        onNodeWithTag("item-list-sorted-0").assertDoesNotExist()
        assertEquals(model.rows.map { it.title }, shownOrder())
    }

    /** The list's titles from top to bottom, as drawn. */
    private fun ComposeUiTest.shownOrder(): List<String> = model3.map { it to onNodeWithTag("row-$it").fetchSemanticsNode().boundsInRoot.top }
        .sortedBy { it.second }.map { it.first }

    private val model3 = listOf("Fence posts", "Kitchen fixes", "Plan the shed")

    @Test
    fun aHiddenPrivateNoteIsNotListedOrFound() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        assertTrue(store.createItem(Item(title = "Secret boiler", roles = Role.NOTE, notebook = nb("Garden"), isPrivate = true)))
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        show(model)
        click(model, "notebook-Garden")
        assertFalse(model.rows.any { it.title == "Secret boiler" })
        click(model, "notebook-all")
        onNodeWithTag("note-lookup").performTextInput("boiler")
        settle(model)
        assertEquals(listOf("Kitchen fixes"), model.rows.map { it.title })
    }

    @Test
    fun allNotesKeepsTheNotebookOrderForMovesAndDrags() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        val garden = nb("Garden")
        for (t in listOf("Seeds", "Tools", "Bulbs")) assertTrue(store.createItem(Item(title = t, roles = Role.NOTE, notebook = garden)))
        // The note with the highest ID goes first, so ID order and the notebook's order differ.
        val inGarden = store.notesInNotebook(garden)
        val top = inGarden.max()
        if (top != inGarden.first()) assertTrue(store.moveNoteBefore(top, inGarden.first()))
        val order = store.notesInNotebook(garden)
        assertNotEquals(order, order.sorted())
        show(model)
        click(model, "notebook-all")
        // Tree order: Inbox's notes, then Garden's in its own order, then Fence's.
        val titles = { ids: List<RecordId> -> ids.map { store.item(it)!!.title } }
        val gardenTitles = titles(order)
        assertEquals(listOf("Plan the shed") + gardenTitles + "Fence posts", model.rows.map { it.title })
        // Move up from the menu acts on that order.
        val second = gardenTitles[1]
        onNodeWithTag("row-$second").performMouseInput { rightClick() }
        settle(model)
        click(model, "item-list-menu-Move up")
        assertEquals(listOf(second, gardenTitles[0]) + gardenTitles.drop(2), titles(store.notesInNotebook(garden)))
        // The first of a notebook can't move up; dragging the last above the first works.
        onNodeWithTag("row-$second").performMouseInput { rightClick() }
        settle(model)
        onNodeWithTag("item-list-menu-Move up").assertIsNotEnabled()
        // A click outside closes the menu.
        onNodeWithTag("note-lookup").performClick()
        settle(model)
        onNodeWithTag("item-list-menu").assertDoesNotExist()
        val now = titles(store.notesInNotebook(garden))
        drag(model, "row-${now.last()}", "row-${now.first()}")
        assertEquals(listOf(now.last()) + now.dropLast(1), titles(store.notesInNotebook(garden)))
    }

    @Test
    fun aNotebookHoldingOnlyHiddenPrivateNotesCantBeDeleted() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        val shed = store.createNotebook("Shed")!!
        assertTrue(store.createItem(Item(title = "Lock code", roles = Role.NOTE, notebook = shed, isPrivate = true)))
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        show(model)
        click(model, "notebook-Shed")
        assertTrue(model.rows.isEmpty())
        click(model, "notebook-delete")
        onNodeWithTag("notebook-delete-refused").assertIsDisplayed()
        assertTrue(store.notebook(shed) != null)
    }

    @Test
    fun aWebLinkInViewOpensOnceAndDoubleClicksStayInView() = runSkikoComposeUiTest(size = NOTE_WINDOW) {
        val model = model()
        assertTrue(store.createItem(Item(title = "Links", body = "[Shop](https://example.com/a|b) here\n- [ ] Buy", roles = Role.NOTE, notebook = nb("Garden"))))
        model.reload()
        val opened = java.util.Collections.synchronizedList(ArrayList<java.net.URI>())
        setContent { HubTheme { HubApp(model, options = AppOptions(null).also { closing += it }, browse = { opened += it }) {} } }
        settle(model)
        click(model, "section-Notes")
        click(model, "row-Links")
        click(model, "note-mode-0")
        assertEquals("Shop here", shown("note-view-0").text)
        // A double click on the link: opened once, and the note stays in View.
        onNodeWithTag("note-view-0").performMouseInput { doubleClick(Offset(6f, height / 2f)) }
        settle(model)
        waitUntil(timeoutMillis = 5_000) { opened.isNotEmpty() }
        Thread.sleep(300)
        assertEquals(listOf("https://example.com/a%7Cb"), opened.map { it.toASCIIString() })
        onNodeWithTag("note-mode-0").assertIsSelected()
        // A double click on a checkbox: no switch to Edit.
        onNodeWithTag("note-view-check-1").performMouseInput { doubleClick() }
        settle(model)
        onNodeWithTag("note-mode-0").assertIsSelected()
    }

    // 15.9 (design D9, mock-up views e and l): the info strip over the note, the body filling the rest.

    private val STYLES = listOf(LightSkin, NativeLightSkin)

    private fun ComposeUiTest.showIn(model: AppModel, skin: Skin) {
        val opts = AppOptions(null).also { closing += it }
        setContent { HubTheme(skin = skin) { HubApp(model, options = opts) {} } }
        settle(model)
        click(model, "section-Notes")
    }

    private fun ComposeUiTest.height(tag: String): Dp = onNodeWithTag(tag).getUnclippedBoundsInRoot().let { it.bottom - it.top }

    @Test
    fun theBodyFillsTheHeightUnderTheStrip() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            showIn(model, skin)
            click(model, "row-Fence posts")
            // The strip is above the title, the body under it takes the rest.
            assertTrue(onNodeWithTag("notebook-picker").getUnclippedBoundsInRoot().bottom < onNodeWithTag("title").getUnclippedBoundsInRoot().top, skin.name)
            assertTrue(height("body") > 500.dp, "${skin.name}: body ${height("body")}")
            click(model, "note-mode-0")
            assertTrue(height("note-view-pane") > 500.dp, "${skin.name}: view ${height("note-view-pane")}")
            onNodeWithTag("note-details").assertDoesNotExist() // the Details button went from Notes
            // Ctrl+D (Details pane) no longer changes Notes.
            onNodeWithTag("item-list").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.D) } }
            settle(model)
            onNodeWithTag("notebook-picker").assertIsDisplayed()
            assertTrue(height("note-view-pane") > 500.dp, skin.name)
            onNodeWithTag("note-stamps").assertIsDisplayed()
        }
    }

    @Test
    fun aTagFromTheFlyoutAndItsMarkSaveAtOnce() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            showIn(model, skin)
            click(model, "row-Fence posts")
            val fence = id("Fence posts")
            fun tags() = store.tagsOf(fence).map { store.tag(it)!!.name }.sorted()
            click(model, "tag-add")
            onNodeWithTag("tag-input").performTextInput("ga")
            settle(model)
            onNodeWithTag("hint-garden").assertDoesNotExist() // it has that tag already
            onNodeWithTag("tag-input").performTextReplacement("posts")
            onNodeWithTag("tag-input").performKeyInput { pressKey(Key.Enter) }
            settle(model)
            assertEquals(listOf("garden", "posts"), tags(), skin.name) // no pause and no Save
            onNodeWithTag("tag-popup").assertDoesNotExist()
            click(model, "untag-posts")
            assertEquals(listOf("garden"), tags(), skin.name)
            // A name in use is offered as it is typed.
            click(model, "row-Kitchen fixes")
            click(model, "tag-add")
            onNodeWithTag("tag-input").performTextInput("gar")
            settle(model)
            click(model, "hint-garden")
            assertEquals(listOf("garden"), store.tagsOf(id("Kitchen fixes")).map { store.tag(it)!!.name })
        }
    }

    @Test
    fun plusLinkNewTaskMakesAndLinksIt() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            showIn(model, skin)
            click(model, "row-Kitchen fixes")
            val kitchen = id("Kitchen fixes")
            click(model, "link-add")
            click(model, "link-new-Task")
            onNodeWithTag("link-new-title").performTextInput("Buy a washer")
            onNodeWithTag("link-new-title").performKeyInput { pressKey(Key.Enter) }
            settle(model)
            val washer = id("Buy a washer")
            assertTrue(store.item(washer)!!.has(Role.TASK), skin.name)
            assertTrue(washer in attachedTo(store, kitchen), skin.name)
            assertEquals(washer, model.selected?.id) // opened, as the device's Link, New
            model.closeWindow()
            settle(model)
        }
    }

    @Test
    fun aLinkChipOpensItsItem() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            showIn(model, skin)
            click(model, "row-Fence posts")
            click(model, "linked-Order gravel")
            assertEquals(id("Order gravel"), model.selected?.id, skin.name)
            assertEquals(Section.Tasks, model.section, skin.name)
            model.closeWindow()
            settle(model)
        }
    }

    @Test
    fun moveUpAndCopyAreInMore() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            assertTrue(store.createItem(Item(title = "Gate", roles = Role.NOTE, notebook = nb("Fence"))))
            model.reload()
            showIn(model, skin)
            click(model, "notebook-Fence")
            assertEquals(listOf("Fence posts", "Gate"), model.rows.map { it.title })
            click(model, "row-Gate")
            click(model, "note-more")
            click(model, "note-up")
            assertEquals(listOf("Gate", "Fence posts"), model.rows.map { it.title }, skin.name)
            // While a sync runs the rows that edit are greyed, Copy isn't.
            model.syncRunning = true
            settle(model)
            click(model, "note-more")
            onNodeWithTag("note-up").assertIsNotEnabled()
            onNodeWithTag("note-down").assertIsNotEnabled()
            onNodeWithTag("note-up").performClick()
            settle(model)
            assertEquals(listOf("Gate", "Fence posts"), model.rows.map { it.title }, skin.name)
            onNodeWithTag("note-more").performClick() // closes the menu
            settle(model)
            model.syncRunning = false
            settle(model)
            click(model, "note-more")
            click(model, "copy")
            onNodeWithTag("copied").assertIsDisplayed()
        }
    }

    @Test
    fun theStripIsGreyedWhileASyncRuns() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            showIn(model, skin)
            click(model, "row-Fence posts")
            model.syncRunning = true
            settle(model)
            for (tag in listOf("notebook-picker", "tag-add", "link-add", "private", "untag-garden", "link-remove-Order gravel")) {
                onNodeWithTag(tag).assertIsNotEnabled()
            }
            // Reading isn't editing (15.9 review): Copy works, and a link chip still opens its item.
            click(model, "note-more")
            onNodeWithTag("edit-event").assertDoesNotExist()
            click(model, "copy")
            onNodeWithTag("copied").assertIsDisplayed()
            click(model, "linked-Order gravel")
            assertEquals(id("Order gravel"), model.selected?.id, skin.name)
            model.closeWindow()
            model.syncRunning = false
            settle(model)
        }
    }

    @Test
    fun chipsWrapAndSayHowManyMoreAfterTwoLines() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            val fence = id("Fence posts")
            val names = (1..14).map { "tag-number-$it" }
            for (n in names) assertTrue(store.tagItem(fence, n))
            model.reload()
            showIn(model, skin)
            click(model, "row-Fence posts")
            onNodeWithTag("strip-more").assertIsDisplayed()
            val shown = names.count { onAllNodes(androidx.compose.ui.test.hasTestTag("tag-$it")).fetchSemanticsNodes().isNotEmpty() }
            assertTrue(shown in 1 until names.size, "${skin.name}: $shown shown")
            // Two lines at most: the strip ends above the dates line, which is above the title.
            val top = onNodeWithTag("notebook-picker").getUnclippedBoundsInRoot().top
            val stamps = onNodeWithTag("note-stamps").getUnclippedBoundsInRoot().top
            assertTrue(stamps - top < 100.dp, "${skin.name}: strip ${stamps - top}")
            onNodeWithTag("tag-add").assertIsDisplayed()
            onNodeWithTag("link-add").assertIsDisplayed()
            click(model, "strip-more")
            onNodeWithTag("strip-more").assertDoesNotExist()
            for (n in names) onNodeWithTag("tag-$n").assertExists()
        }
    }

    @Test
    fun theStripsTextHasEnoughContrast() {
        val problems = mutableListOf<String>()
        for (skin in listOf(LightSkin, DarkSkin, NativeLightSkin, NativeDarkSkin)) {
            val c = skin.colors
            val pairs = mapOf(
                "dates, Saving..., Copied" to contrastRatio(c.secondary, c.background),
                "flyout hint" to contrastRatio(c.secondary, c.background),
                "title and menu rows" to contrastRatio(c.text, c.background),
            )
            for ((what, r) in pairs) if (r < 4.5) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // 15.9 review: the header scrolls past its share, so a long link search or many tags never squeeze the body away.
    @Test
    fun manyHitsOrTagsLeaveTheBodyItsHeight() {
        for (skin in STYLES) runSkikoComposeUiTest(size = Size(1280f, 800f)) {
            val model = model()
            for (n in 1..30) assertTrue(store.createItem(Item(title = "Hit %02d".format(n), roles = Role.NOTE, notebook = nb("Inbox"))))
            val fence = id("Fence posts")
            for (n in 1..40) assertTrue(store.tagItem(fence, "many-tag-$n"))
            model.reload()
            showIn(model, skin)
            click(model, "notebook-Fence") // the list is long otherwise
            click(model, "row-Fence posts")
            click(model, "link-add")
            click(model, "link-existing")
            onNodeWithTag("link-search").performTextInput("Hit")
            settle(model)
            assertEquals(30, model.linkHits.count { it.title.startsWith("Hit ") }, skin.name)
            assertTrue(height("body") > 200.dp, "${skin.name}: body ${height("body")}")
            // The hits scroll in their own pane, inside the header's.
            onNodeWithTag("link-hits").performScrollTo()
            onNodeWithTag("hit-Hit 30").performScrollTo()
            onNodeWithTag("hit-Hit 30").assertIsDisplayed()
            click(model, "hit-Hit 30")
            assertTrue(id("Hit 30") in attachedTo(store, fence), skin.name)
            onNodeWithTag("link-search-panel").assertDoesNotExist() // linking closes the search
            click(model, "strip-more")
            assertTrue(height("body") > 200.dp, "${skin.name}: body ${height("body")} with every tag shown")
            onNodeWithTag("strip-chips").performScrollTo()
            onNodeWithTag("tag-many-tag-40").performScrollTo()
            onNodeWithTag("tag-many-tag-40").assertIsDisplayed()
            click(model, "untag-many-tag-40")
            assertFalse(store.tagsOf(fence).any { store.tag(it)!!.name == "many-tag-40" }, skin.name)
        }
    }
}
