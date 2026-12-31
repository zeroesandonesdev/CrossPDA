package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.DIALOG_WIDTH
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.hasAnyAncestor
import org.crosspda.hub.desktop.ui.skin.SkinStyle
import androidx.compose.ui.test.assertTextContains
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.unit.dp
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.platform.ClipboardManager
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.test.assertIsNotSelected
import androidx.compose.ui.test.requestFocus
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.getBoundsInRoot
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.click
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.performMultiModalInput
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.rightClick
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.test.withKeyDown
import androidx.compose.ui.text.AnnotatedString
import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.skin.HubTheme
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
import org.crosspda.hub.sync.HubSync
import java.io.File
import java.nio.file.Files
import kotlin.test.AfterTest
import kotlin.test.Test
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.components.contrastRatio
import org.crosspda.hub.desktop.ui.components.legibleText
import androidx.compose.ui.graphics.compositeOver
import org.crosspda.hub.desktop.ui.components.DIALOG_FILL_BODY
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

private val TASK_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

private class TaskClock(var now: Long = 1_798_804_800_000) : WallClock {
    override fun nowMs() = now
}

private const val T_TODAY = 20270105

/** The app window's size (Main.kt: 1100 x 720 dp, at density 1 here). */
private val T_WINDOW = Size(1100f, 720f)

/**
 * The Tasks table, its details pane and the task edit window (redesign
 * group 5, design D7 and D10), with the `basic` fixture: Order gravel
 * (tagged garden, with the subtask Measure the path) and Plan the shed.
 */
@OptIn(ExperimentalTestApi::class)
class TasksTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private val closing = ArrayList<AutoCloseable>()
    private lateinit var dir: File
    private lateinit var store: PimStore
    private lateinit var sync: HubSync
    private val clock = TaskClock()

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        closing.forEach { it.close() }
        folders.forEach { it.deleteRecursively() }
    }

    private fun model(): AppModel {
        dir = Files.createTempDirectory("hub-tasks").toFile().also { folders += it }
        TASK_FIXTURES.resolve("logs/basic.log").copyTo(File(dir, "records-1.log"))
        store = PimStore(JvmFiles(), clock, SecureRandomSource, dir.path).also {
            assertNotEquals(Log.OpenStatus.Failed, it.open().log.status)
            // As the hub at open: the fixture's note-and-task "Plan the shed" becomes a note and a task (tasks-without-notebooks D4).
            assertEquals(0, it.tidyTasks())
        }
        val peers = SyncFile(JvmFiles(), dir.path, store.clock) { store.copyId }
        assertTrue(peers.open())
        sync = HubSync(store, peers) { T_TODAY }
        return AppModel(store, Any(), sync, today = { T_TODAY }, nowMs = { clock.now }).also { models += it }
    }

    // A task first: after the tidy, "Plan the shed" is a note and a task.
    private fun id(title: String): RecordId = store.itemsWithRole(0xFF, PimStore.Hidden.Include).filter { store.item(it)!!.title == title }
        .sortedByDescending { store.item(it)!!.has(Role.TASK) }.first()

    private fun task(title: String, due: Int? = null, category: String = "", done: Boolean = false, rule: String = "", handled: Int? = null): RecordId {
        val t = Item(title = title, roles = Role.TASK, dueDate = due, repeatRule = rule, lastHandled = handled)
        if (done) org.crosspda.hub.store.setDone(t, true, clock.now)
        assertTrue(store.createItem(t))
        if (category.isNotEmpty()) assertTrue(store.tagItem(t.id, category))
        return t.id
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        repeat(2) {
            model.awaitIdle()
            waitForIdle()
        }
    }

    private fun ComposeUiTest.press(model: AppModel, tag: String) {
        onNodeWithTag(tag).performClick()
        settle(model)
    }

    private fun ComposeUiTest.tasks(model: AppModel, clipboard: ClipboardManager? = null, options: AppOptions? = null, skin: Skin? = null) {
        setContent {
            HubTheme(skin = skin) {
                if (clipboard != null) CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubApp(model, options = options) {} }
                else HubApp(model, options = options) {}
            }
        }
        settle(model)
        press(model, "section-Tasks")
    }

    /** Ctrl+click: adds the row to the selection. */
    private fun ComposeUiTest.ctrlClick(model: AppModel, id: RecordId) {
        onNodeWithTag("tasks-row-$id").performMultiModalInput { key { keyDown(Key.CtrlLeft) }; mouse { click() }; key { keyUp(Key.CtrlLeft) } }
        settle(model)
    }

    private fun ComposeUiTest.menu(model: AppModel, title: String, entry: String) {
        onNodeWithTag("row-$title").performMouseInput { rightClick() }
        waitForIdle()
        press(model, "tasks-menu-$entry")
    }

    private fun ComposeUiTest.openTask(model: AppModel, title: String) {
        onNodeWithTag("row-$title").performMouseInput { doubleClick() }
        settle(model)
        onNodeWithTag("task-window").assertIsDisplayed()
    }

    /** [block] in a fresh window in the Classic and the Native style (15.5's dialog tests). */
    private fun taskStyles(size: Size = T_WINDOW, block: ComposeUiTest.(Skin) -> Unit) {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = size) { block(skin) }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    private fun tagNames(id: RecordId) = store.tagsOf(id).map { store.tag(it)!!.name }.sorted()

    private class Board : ClipboardManager {
        var text: String? = null
        override fun getText() = text?.let { AnnotatedString(it) }
        override fun setText(annotatedString: AnnotatedString) {
            text = annotatedString.text
        }
    }

    // --- The rows (PimList.cpp taskRows) ---

    @Test
    fun rowsFollowTheDevicesShowRangeAndCategory() {
        model()
        val gravel = id("Order gravel")
        val path = id("Measure the path")
        val shed = id("Plan the shed")
        // Tuesdays from 2026-12-22; the 29th was missed, today (5 January) is next.
        val bins = task("Bins", due = 20261222, rule = "FREQ=WEEKLY;BYDAY=TU", handled = 20261222)
        val old = task("Old", done = true)
        val far = task("Far", due = 20270401)
        fun keys(view: TaskView) = taskLines(store, view, T_TODAY).map { it.key }

        val open = taskLines(store, TaskView(), T_TODAY)
        assertTrue(old !in open.map { it.id })
        // The missed row and the next row, the next waiting on the missed one.
        val binRows = open.filter { it.id == bins }
        assertEquals(listOf(20261229, 20270105), binRows.map { it.due })
        assertEquals(listOf(true, false), binRows.map { it.missed })
        assertEquals(listOf(true, false), binRows.map { it.tickable })
        // The subtask follows its parent, one level in.
        val g = open.indexOfFirst { it.id == gravel }
        assertEquals(path, open[g + 1].id)
        assertEquals(1, open[g + 1].depth)

        assertTrue(old.toString() in keys(TaskView(show = TaskShow.All)))
        assertEquals(listOf(old.toString()), keys(TaskView(show = TaskShow.Completed)))
        assertFalse(far.toString() in keys(TaskView(range = TaskRange.Next30Days)))
        assertTrue(shed.toString() in keys(TaskView(range = TaskRange.Next30Days))) // no due date: always in
        // The category is the topmost parent's: the untagged subtask stays with Order gravel.
        assertEquals(setOf(gravel, path), taskLines(store, TaskView(category = CategoryFilter.Named("garden")), T_TODAY).map { it.id }.toSet())
        assertFalse(gravel in taskLines(store, TaskView(category = CategoryFilter.None), T_TODAY).map { it.id })
        // Title order, and a header sort on top of it; subtasks stay under their parent.
        val byTitle = taskLines(store, TaskView(order = TaskOrder.Title), T_TODAY).filter { it.depth == 0 }.map { it.title }
        assertEquals(byTitle.sortedBy { it.lowercase() }, byTitle)
        val byDueDown = taskLines(store, TaskView(header = TaskHeaderSort(TaskColumn.Due, ascending = false)), T_TODAY)
        assertEquals(far, byDueDown.first { it.due != 0 }.id)
        val sorted = byDueDown.indexOfFirst { it.id == gravel }
        assertEquals(path, byDueDown[sorted + 1].id)
    }

    @Test
    fun collapsedParentsHideTheirSubtasks() {
        val a = RecordId.random(SecureRandomSource)
        val b = RecordId.random(SecureRandomSource)
        val c = RecordId.random(SecureRandomSource)
        val d = RecordId.random(SecureRandomSource)
        fun line(id: RecordId, depth: Int) = TaskLine(id, "x", 0, 3, false, "", false, depth)
        val lines = listOf(line(a, 0), line(b, 1), line(c, 2), line(d, 0))
        assertEquals(setOf(a, b), parentLines(lines))
        assertEquals(listOf(a, d), visibleLines(lines, setOf(a)).map { it.id })
        assertEquals(listOf(a, b, d), visibleLines(lines, setOf(b)).map { it.id })
    }

    // --- The table ---

    // Spec "Changing the category of several tasks": the device's rule, subtasks follow and other tags go.
    @Test
    fun changingTheCategoryOfSeveralTasks() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val paint = task("Paint the fence", category = "Errands")
        val gravel = id("Order gravel")
        val shed = id("Plan the shed")
        assertTrue(store.tagItem(gravel, "joplin"))
        tasks(model)
        press(model, "row-Order gravel")
        ctrlClick(model, shed)
        ctrlClick(model, paint)
        assertEquals(3, model.taskSelection.size)
        menu(model, "Plan the shed", "Change category")
        onNodeWithTag("change-category").assertIsDisplayed()
        // 16.10: a 640 dp card with the categories as chips and New category in its own group.
        val cardWidth = with(density) { onNodeWithTag("change-category").fetchSemanticsNode().size.width.toDp().value }
        assertEquals(DIALOG_WIDTH, cardWidth, 0.5f)
        onNode(hasTestTag("change-category-Errands") and hasAnyAncestor(hasTestTag("change-category-chips"))).assertExists()
        onNode(hasTestTag("change-category-new") and hasAnyAncestor(hasTestTag("change-category-new-group"))).assertExists()
        val check = controlProblems("change-category")
        assertTrue(check.visited >= 4 && check.problems.isEmpty(), check.problems.joinToString())
        press(model, "change-category-new")
        onNodeWithTag("change-category-new").performTextReplacement("Home")
        press(model, "change-category-ok")
        for (t in listOf(gravel, shed, paint)) assertEquals(listOf("Home"), tagNames(t))
        assertEquals(listOf("Home"), tagNames(id("Measure the path"))) // the subtask follows its parent
        assertEquals(listOf("Home"), model.taskLines.map { it.category }.distinct())
        // A category picked from the list, for one task.
        press(model, "row-Plan the shed")
        menu(model, "Plan the shed", "Change category")
        press(model, "change-category-Errands")
        assertEquals(listOf("Errands"), tagNames(shed))
        // Escape closes it, changing nothing.
        menu(model, "Plan the shed", "Change category")
        onNodeWithTag("change-category").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        onNodeWithTag("change-category").assertDoesNotExist()
        assertEquals(listOf("Errands"), tagNames(shed))
    }

    @Test
    fun severalRowsAreCopiedMarkedDoneAndDeleted() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val board = Board()
        val bins = task("Bins", due = 20261222, rule = "FREQ=WEEKLY;BYDAY=TU", handled = 20261222)
        val shed = id("Plan the shed")
        tasks(model, board)
        press(model, "row-Plan the shed")
        ctrlClick(model, bins) // the next row, which waits on the missed one: it can't be ticked
        press(model, "tool-copy")
        assertEquals(setOf("Plan the shed", "Bins"), board.text!!.lines().toSet())
        menu(model, "Plan the shed", "Mark done")
        assertTrue(store.item(shed)!!.done)
        assertEquals(20261222, store.item(bins)!!.lastHandled) // skipped, as the device (review L6)
        // The missed row ticks its own date.
        press(model, "task-show-1")
        menu(model, "Bins-missed", "Mark done")
        assertEquals(20261229, store.item(bins)!!.lastHandled)
        assertFalse(store.item(bins)!!.done)
        // Delete, on a selection the table still shows.
        val gravel = id("Order gravel")
        val path = id("Measure the path")
        press(model, "row-Order gravel")
        ctrlClick(model, path)
        onRoot().performKeyInput { pressKey(Key.Delete) }
        settle(model)
        assertNotNull(store.item(gravel)!!.trashedAt)
        assertNotNull(store.item(path)!!.trashedAt)
        assertTrue(model.taskSelection.isEmpty())
    }

    @Test
    fun cutAndPasteMakeTasksFromLines() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val board = Board()
        tasks(model, board)
        val shed = id("Plan the shed")
        menu(model, "Plan the shed", "Cut")
        assertEquals("Plan the shed", board.text)
        assertNotNull(store.item(shed)!!.trashedAt)
        board.text = "Buy nails\n\n  Sweep up  "
        menu(model, "Order gravel", "Paste")
        val titles = store.itemsWithRole(Role.TASK).map { store.item(it)!!.title }
        assertTrue("Buy nails" in titles)
        assertTrue("Sweep up" in titles)
        assertEquals(1, titles.count { it == "Buy nails" })
    }

    // 16.8 review: a dropdown fits its text and never stretches to fill its line, so at 960 x 600 with the details pane
    // the filter row keeps each label with its control; in Classic and Native.
    @Test
    fun theFilterDropDownsFitTheirText() = taskStyles(Size(960f, 600f)) { skin ->
        val model = model()
        tasks(model, skin = skin)
        onNodeWithTag("task-details").assertIsDisplayed()
        fun width(tag: String) = onNodeWithTag(tag).getBoundsInRoot().let { it.right - it.left }
        // With the details pane: the dropdowns are their own width, not their line's.
        assertTrue(width("task-category") <= 200.dp, "task-category is ${width("task-category")}")
        assertTrue(width("task-sort") <= 200.dp, "task-sort is ${width("task-sort")}")
        assertEquals(emptyList(), cutButtonLabels())
        // Without it there is room: Sort by sits on the line of the date range switch, after it.
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.D) } }
        settle(model)
        onNodeWithTag("task-details").assertDoesNotExist()
        // With no notebook column the date range switch fits on the first line; Sort by wraps with its label.
        val range = onNodeWithTag("task-range").getBoundsInRoot()
        val show = onNodeWithTag("task-show").getBoundsInRoot()
        assertTrue(show.top < range.bottom && range.top < show.bottom && range.left > show.right, "the range beside Show: $show $range")
        val sort = onNodeWithTag("task-sort").getBoundsInRoot()
        val sortLabel = onNodeWithText("Sort by").getBoundsInRoot()
        assertTrue(sort.top < sortLabel.bottom && sortLabel.top < sort.bottom && sort.left > sortLabel.right, "Sort by beside its label: $sortLabel $sort")
        val category = onNodeWithTag("task-category").getBoundsInRoot()
        assertTrue(show.top < category.bottom && category.top < show.bottom, "Show beside Category: $category $show")
    }

    // 16.3: Category and Sort by are dropdowns. Picking a category by click and by keys filters the table, the open
    // list floats over the table without moving it, and the notice is a message bar whose OK dismisses it; in
    // Classic and Native.
    @Test
    fun theFiltersAreDropDownsAndTheNoticeIsABar() = taskStyles { skin ->
        val model = model()
        val loose = task("Sweep the yard")
        tasks(model, skin = skin)
        assertDropDown("task-category", "All categories")
        if (skin.style == SkinStyle.Classic) {
            // The closed dropdown's border: the secondary colour, as a plain button's (3:1, A11yTest).
            val m = onNodeWithTag("task-category").captureToImage().toPixelMap()
            assertTrue((0 until m.width).count { m[it, 0] == skin.colors.secondary } > m.width / 2, "the dropdown's border")
        }
        assertDropDown("task-sort", model.taskView.order.label)
        val table = onNodeWithTag("tasks").getBoundsInRoot()
        onNodeWithTag("task-category").performClick()
        waitForIdle()
        onNodeWithTag("task-category-list").assertIsDisplayed()
        assertEquals(table, onNodeWithTag("tasks").getBoundsInRoot(), "the open list leaves the table where it was")
        press(model, "task-category-garden")
        onNodeWithTag("task-category-list").assertDoesNotExist()
        assertEquals(CategoryFilter.Named("garden"), model.taskView.category)
        assertEquals(setOf("Order gravel", "Measure the path"), model.taskLines.map { it.title }.toSet())
        assertDropDown("task-category", "garden")
        // By keys: Enter opens the list, Home goes to All, Down to No category, Enter picks it.
        onNodeWithTag("task-category").requestFocus()
        onNodeWithTag("task-category").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        onNodeWithTag("task-category-list").performKeyInput { pressKey(Key.MoveHome); pressKey(Key.DirectionDown); pressKey(Key.Enter) }
        settle(model)
        assertEquals(CategoryFilter.None, model.taskView.category)
        assertTrue(loose in model.taskLines.map { it.id })
        assertTrue(model.taskLines.none { it.title == "Order gravel" })
        // Sort by, by keys: End picks the last order.
        onNodeWithTag("task-sort").requestFocus()
        onNodeWithTag("task-sort").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        onNodeWithTag("task-sort-list").performKeyInput { pressKey(Key.MoveEnd); pressKey(Key.Enter) }
        settle(model)
        assertEquals(TaskOrder.entries.last(), model.taskView.order)
        assertDropDown("task-sort", TaskOrder.entries.last().label)
        // A header sort shows as "Column"; picking the order shown before then ends the header sort.
        onNodeWithTag("tasks-head-1", useUnmergedTree = true).performClick()
        settle(model)
        assertNotNull(model.taskView.header)
        assertDropDown("task-sort", "Column")
        press(model, "task-sort")
        press(model, "task-sort-${model.taskView.order.name}")
        assertNull(model.taskView.header)
        assertDropDown("task-sort", model.taskView.order.label)
        // A filter whose category has since gone (deleted, as a sync from the device can) still names it.
        press(model, "task-category")
        press(model, "task-category-garden")
        model.awaitIdle()
        val garden = assertNotNull(store.tagNamed("garden"))
        for (t in store.itemsWithTag(garden)) assertTrue(store.untagItem(t, garden))
        // PimStore.deleteRecord is internal to the shared module; the tests reach it as beginSession does HubSync's.
        val delete = PimStore::class.java.getMethod("deleteRecord\$crosspda_hub_shared", Int::class.javaPrimitiveType, RecordId::class.java, Pair::class.java)
        assertEquals(true, delete.invoke(store, org.crosspda.hub.store.TYPE_TAG, garden, null))
        model.reload()
        settle(model)
        assertFalse("garden" in model.tagNames)
        assertEquals(CategoryFilter.Named("garden"), model.taskView.category)
        assertDropDown("task-category", "garden")
        press(model, "task-category")
        press(model, "task-category-none")

        // A notice: a note typed here while a sync changed it is kept in a conflict note.
        openTask(model, "Sweep the yard")
        press(model, "task-page-1")
        onNodeWithTag("task-body").performTextReplacement("Mine")
        waitForIdle()
        model.awaitIdle()
        assertTrue(store.saveItem(store.item(loose)!!.apply { body = "Theirs" }))
        press(model, "task-window-ok")
        onNodeWithTag("edit-notice-bar").assertIsDisplayed()
        onNodeWithTag("edit-notice").assertTextContains("conflict note", substring = true)
        press(model, "notice-ok")
        onNodeWithTag("edit-notice-bar").assertDoesNotExist()
        assertNull(model.editNotice)
    }

    @Test
    fun subtasksFoldAndTheFiltersAndSortApply() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        task("Old", done = true)
        tasks(model)
        onNodeWithTag("row-Measure the path").assertIsDisplayed()
        onNodeWithTag("task-fold-Order gravel", useUnmergedTree = true).performClick()
        settle(model)
        onNodeWithTag("row-Measure the path").assertDoesNotExist()
        onNodeWithTag("task-fold-Order gravel", useUnmergedTree = true).performClick()
        settle(model)
        onNodeWithTag("row-Measure the path").assertIsDisplayed()

        onNodeWithTag("row-Old").assertDoesNotExist()
        press(model, "task-show-2") // Completed
        onNodeWithTag("row-Old").assertIsDisplayed()
        onNodeWithTag("row-Order gravel").assertDoesNotExist()
        press(model, "task-show-0")
        press(model, "task-category")
        press(model, "task-category-garden")
        assertEquals(setOf("Order gravel", "Measure the path"), model.taskLines.map { it.title }.toSet())
        press(model, "task-category")
        press(model, "task-category-all")
        press(model, "task-sort")
        press(model, "task-sort-Title")
        assertEquals(TaskOrder.Title, model.taskView.order)
        val tops = model.taskLines.filter { it.depth == 0 }.map { it.title }
        assertEquals(tops.sortedBy { it.lowercase() }, tops)
        // A header click sorts by that column, again the other way.
        onNodeWithTag("tasks-head-1", useUnmergedTree = true).performClick()
        settle(model)
        assertEquals(TaskHeaderSort(TaskColumn.Priority, true), model.taskView.header)
        onNodeWithTag("tasks-head-1", useUnmergedTree = true).performClick()
        settle(model)
        assertEquals(TaskHeaderSort(TaskColumn.Priority, false), model.taskView.header)
    }

    // hub-app privacy: with a PIN, a private task is in no row, pane or Copy.
    @Test
    fun withAPinAPrivateTaskLeavesTheTable() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val board = Board()
        val secret = task("Secret gift")
        assertTrue(store.saveItem(store.item(secret)!!.apply { isPrivate = true }))
        tasks(model, board)
        // No PIN: shown, with its lock.
        onNodeWithTag("row-Secret gift").assertIsDisplayed()
        assertTrue(model.taskLines.single { it.id == secret }.locked)
        press(model, "row-Secret gift")
        onNodeWithTag("task-details-title").assertIsDisplayed()
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        settle(model)
        onNodeWithTag("row-Secret gift").assertDoesNotExist()
        assertTrue(model.taskLines.none { it.id == secret })
        assertTrue(model.taskSelection.isEmpty())
        assertNull(model.selected)
        onNodeWithTag("task-details-title").assertTextEquals("No task picked")
    }

    // 16.12: Tasks' Look up keeps the tasks whose title or note has the text, and the parents of those that do;
    // a hidden private task never matches.
    @Test
    fun lookUpFindsTitlesNotesAndKeepsTheParent() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val gravel = id("Order gravel")
        assertTrue(store.saveItem(store.item(gravel)!!.apply { body = "Ask Bob for a quote" }))
        val secret = task("Secret quote")
        assertTrue(store.saveItem(store.item(secret)!!.apply { isPrivate = true }))
        tasks(model)
        val shownBefore = model.taskLines.size
        onNodeWithTag("task-lookup").performTextInput("path")
        settle(model)
        // The subtask that has it, under its parent; nothing else.
        val parent = store.item(store.parentOf(id("Measure the path")))!!.title
        assertEquals(listOf(parent to 0, "Measure the path" to 1), model.taskLines.map { it.title to it.depth })
        onNodeWithTag("task-lookup").performTextReplacement("QUOTE")
        settle(model)
        // The note text counts; no PIN yet, so the private one shows too.
        assertEquals(setOf("Order gravel", "Secret quote"), model.taskLines.map { it.title }.toSet())
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        model.reload()
        settle(model)
        assertEquals(listOf("Order gravel"), model.taskLines.map { it.title })
        onNodeWithTag("task-lookup").performTextReplacement("")
        settle(model)
        assertEquals(shownBefore - 1, model.taskLines.size) // all again, less the hidden one
    }

    // Spec "Hiding the details pane": remembered across a restart.
    @Test
    fun hidingTheDetailsPane() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val options = Options(dir).also { closing += it }
        var opts by mutableStateOf(AppOptions(options, readSettings(options)).also { closing += it })
        setContent { HubTheme { HubApp(model, options = opts) {} } }
        settle(model)
        press(model, "section-Tasks")
        onNodeWithTag("task-details").assertIsDisplayed()
        press(model, "task-details-hide")
        onNodeWithTag("task-details").assertDoesNotExist()
        // Written on the options worker: wait for it.
        val until = System.currentTimeMillis() + 5_000
        while (readSettings(options).detailsPanes && System.currentTimeMillis() < until) Thread.sleep(20)
        assertFalse(readSettings(options).detailsPanes)
        // "Restart": the options read again.
        opts = AppOptions(options, readSettings(options)).also { closing += it }
        settle(model)
        onNodeWithTag("task-details").assertDoesNotExist()
        press(model, "section-Contacts")
        onNodeWithTag("contact-details").assertDoesNotExist()
        // Ctrl+D brings them back.
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.D) } }
        settle(model)
        onNodeWithTag("contact-details").assertIsDisplayed()
    }

    // --- The task window ---

    // Spec "Cancel keeps the item unchanged", for a task.
    @Test
    fun cancelKeepsTheTaskUnchanged() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val gravel = id("Order gravel")
        val before = store.item(gravel)!!
        val count = store.log.slots.size
        openTask(model, "Order gravel")
        onNodeWithTag("task-title").performTextReplacement("Order sand")
        press(model, "priority-1")
        press(model, "tag-remove-garden")
        press(model, "task-window-cancel")
        onNodeWithTag("task-window").assertDoesNotExist()
        val after = store.item(gravel)!!
        assertEquals(before.title, after.title)
        assertEquals(before.priority, after.priority)
        assertEquals(listOf("garden"), tagNames(gravel))
        assertEquals(count, store.log.slots.size)
    }

    // A body a sync changed while the window was open keeps the synced text; the typed one goes to a conflict note (D7).
    @Test
    fun aSyncedNoteBodyMakesAConflictNote() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val gravel = id("Order gravel")
        openTask(model, "Order gravel")
        press(model, "task-page-1")
        onNodeWithTag("task-body").performTextReplacement("Mine")
        model.awaitIdle()
        assertTrue(store.saveItem(store.item(gravel)!!.apply { body = "Theirs"; priority = 1 }))
        press(model, "task-page-0")
        press(model, "priority-5")
        press(model, "task-window-ok")
        val g = store.item(gravel)!!
        assertEquals("Theirs", g.body)
        assertEquals(5, g.priority) // the typed field, newest wins
        assertTrue(model.editNotice!!.contains("conflict note"))
        assertTrue(store.itemsWithRole(Role.NOTE).any { store.item(it)!!.body.contains("Mine") })
    }

    // Opening a subtask or parent with changes typed asks first (design D10).
    @Test
    fun openingAnotherTaskWithChangesAsksFirst() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val gravel = id("Order gravel")
        openTask(model, "Order gravel")
        onNodeWithTag("task-title").performTextReplacement("Order sand")
        onNodeWithTag("subtask-Measure the path").performScrollTo().performClick()
        settle(model)
        onNodeWithTag("open-ask").assertIsDisplayed()
        press(model, "open-ask-keep")
        onNodeWithTag("open-ask").assertDoesNotExist()
        assertEquals(gravel, model.itemWindow?.item?.id)
        onNodeWithTag("subtask-Measure the path").performScrollTo().performClick()
        settle(model)
        press(model, "open-ask-discard")
        assertEquals("Measure the path", model.itemWindow?.item?.title)
        assertEquals("Order gravel", store.item(gravel)!!.title)
        // From the subtask: Save, then its parent opens.
        onNodeWithTag("task-title").performTextReplacement("Measure the paths")
        onNodeWithTag("parent-task").performScrollTo().performClick()
        settle(model)
        press(model, "open-ask-save")
        assertEquals("Measure the paths", store.item(id("Measure the paths"))!!.title)
        assertEquals(gravel, model.itemWindow?.item?.id)
    }

    // A refused OK writes nothing and keeps the window and its error (the item was trashed on another copy).
    @Test
    fun aTaskTrashedElsewhereIsNotWritten() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val shed = id("Plan the shed")
        openTask(model, "Plan the shed")
        // A field (the priority): a title alone to a deleted task is kept as a new note instead, as in the event window.
        press(model, "priority-${if (store.item(shed)!!.priority == 5) 4 else 5}")
        model.awaitIdle()
        assertTrue(store.trashItem(shed))
        val count = store.log.slots.size
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertIsDisplayed()
        onNodeWithTag("task-problem").assertIsDisplayed()
        assertEquals(count, store.log.slots.size)
        press(model, "task-window-cancel")
        onNodeWithTag("task-window").assertDoesNotExist()
    }

    // Review L4 and L5: refusals that depend on the store are checked before anything is written.
    @Test
    fun repeatRefusalsComeBeforeAnyWrite() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val shed = id("Plan the shed")
        assertTrue(store.saveItem(store.item(shed)!!.apply { dueDate = 20270110; priority = 3 }))
        model.reload()
        settle(model)
        openTask(model, "Plan the shed")
        press(model, "priority-5")
        press(model, "due-none")
        model.awaitIdle()
        // A sync makes it repeat: it can't lose its due date now.
        assertTrue(store.saveItem(store.item(shed)!!.apply { repeatRule = "FREQ=WEEKLY" }))
        val count = store.log.slots.size
        press(model, "task-window-ok")
        onNodeWithTag("task-problem").assertIsDisplayed()
        assertTrue(model.windowSaveProblem!!.contains("needs a due date"), model.windowSaveProblem)
        assertEquals(count, store.log.slots.size) // not even the priority
        press(model, "task-window-cancel")

        // Done unticked, but a sync made the task repeating meanwhile: refused with the reason.
        val path = task("Sweep up", due = 20270101, done = true)
        press(model, "task-show-1")
        openTask(model, "Sweep up")
        press(model, "task-done")
        model.awaitIdle()
        assertTrue(store.saveItem(store.item(path)!!.apply { repeatRule = "FREQ=DAILY" }))
        val before = store.log.slots.size
        press(model, "task-window-ok")
        assertTrue(model.windowSaveProblem!!.contains("repeat was changed on another copy"), model.windowSaveProblem)
        assertEquals(before, store.log.slots.size)
    }

    // tasks-without-notebooks D1 and D8: no notebook column and no Notebook row; a new task is in no notebook,
    // whatever notebook Notes shows, and Tasks lists every task.
    @Test
    fun tasksAreInNoNotebook() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        store.createNotebook("Orchard")!!
        tasks(model)
        onNodeWithTag("notebook-all").assertDoesNotExist()
        onNodeWithTag("notebook-Orchard").assertDoesNotExist()
        openTask(model, "Plan the shed")
        onNodeWithTag("notebook-field").assertDoesNotExist()
        press(model, "task-window-cancel")
        val all = model.taskLines.size
        press(model, "section-Notes")
        press(model, "notebook-Orchard")
        press(model, "section-Tasks")
        assertEquals(all, model.taskLines.size) // the Notes notebook isn't used
        press(model, "tool-new")
        onNodeWithTag("task-title").performTextReplacement("Weed")
        press(model, "task-window-ok")
        assertTrue(store.item(id("Weed"))!!.notebook.isZero)
        assertEquals(all + 1, model.taskLines.size)
    }

    // tasks-without-notebooks D3: the Time row gives a task the event role, and takes it away again.
    @Test
    fun theTimeRowAddsAndRemovesTheEventRole() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val shed = id("Plan the shed")
        openTask(model, "Plan the shed")
        press(model, "task-time-add")
        onNodeWithTag("task-time-date").performTextReplacement("2027-01-08")
        onNodeWithTag("task-time-start").performTextReplacement("10:00")
        onNodeWithTag("task-time-end").performTextReplacement("09:00")
        press(model, "task-window-ok")
        onNodeWithTag("task-problem").assertIsDisplayed() // the end before the start
        assertFalse(store.item(shed)!!.has(Role.EVENT))
        onNodeWithTag("task-time-end").performTextReplacement("11:30")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        val timed = store.item(shed)!!
        assertEquals(Role.TASK or Role.EVENT, timed.roles)
        assertEquals(20270108, timed.startDate)
        assertEquals(10 * 60, timed.startTime)
        assertEquals(11 * 60 + 30, timed.endTime)
        assertTrue(timed.notebook.isZero)
        // All day, then Remove time.
        openTask(model, "Plan the shed")
        press(model, "task-time-allday")
        press(model, "task-window-ok")
        assertTrue(store.item(shed)!!.allDay)
        assertNull(store.item(shed)!!.startTime)
        openTask(model, "Plan the shed")
        press(model, "task-time-remove")
        press(model, "task-window-ok")
        val untimed = store.item(shed)!!
        assertEquals(Role.TASK, untimed.roles)
        assertEquals(0, untimed.startDate)
        // A new task with a time is made as a task and event in one write.
        press(model, "tool-new")
        onNodeWithTag("task-title").performTextReplacement("Call the builder")
        press(model, "task-time-add")
        press(model, "task-window-ok")
        val call = store.item(id("Call the builder"))!!
        assertEquals(Role.TASK or Role.EVENT, call.roles)
        assertEquals(T_TODAY, call.startDate)
    }

    /** A task with a time: 10:00-11:00 on [start], as the device makes one. */
    private fun timedTask(title: String, start: Int, due: Int? = null, rule: String = "", handled: Int? = null, excluded: List<Int> = emptyList()): RecordId {
        val t = Item(
            title = title, roles = Role.TASK or Role.EVENT, startDate = start, startTime = 600, endTime = 660, dueDate = due,
            repeatRule = rule, lastHandled = handled, excludedDates = excluded.toMutableList(),
        )
        assertTrue(store.createItem(t))
        return t.id
    }

    // Review M2, the Bins case: weekly from Wednesday with a Monday due date. Remove time makes the start's date the
    // due date, so it keeps Wednesdays, and the excluded dates go.
    @Test
    fun removeTimeKeepsTheRepeatsDay() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val bins = timedTask("Bins", start = 20270106, due = 20270104, rule = "FREQ=WEEKLY", handled = 20270104, excluded = listOf(20270113))
        tasks(model)
        openTask(model, "Bins")
        press(model, "task-time-remove")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        val t = store.item(bins)!!
        assertEquals(Role.TASK, t.roles)
        assertEquals(20270106, t.dueDate)
        assertEquals("FREQ=WEEKLY", t.repeatRule)
        assertEquals(emptyList(), t.excludedDates)
        assertEquals(20270104, t.lastHandled) // not restarted
    }

    // Review M2: a task with a time and no due date keeps its date when the time goes; a typed due date wins.
    @Test
    fun removeTimeGivesTheStartAsTheDueDate() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val call = timedTask("Call the builder", start = 20270110)
        val skip = timedTask("Skip hire", start = 20270111, rule = "FREQ=WEEKLY")
        tasks(model)
        openTask(model, "Call the builder")
        press(model, "task-time-remove")
        press(model, "task-window-ok")
        assertEquals(Role.TASK, store.item(call)!!.roles)
        assertEquals(20270110, store.item(call)!!.dueDate)
        // A repeating one with no due date: the draft accepts the blank due date, and the typed one wins.
        openTask(model, "Skip hire")
        press(model, "task-time-remove")
        onNodeWithTag("task-due").performTextReplacement("2027-01-12")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertEquals(Role.TASK, store.item(skip)!!.roles)
        assertEquals(20270112, store.item(skip)!!.dueDate)
    }

    // Review M1: On days on a task with a time repeats its event: the start moves to the first ticked day, no due
    // date is added, and it counts again from today.
    @Test
    fun onDaysOnATaskWithATimeMovesItsStart() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val gym = timedTask("Gym", start = 20270106) // a Wednesday
        tasks(model)
        openTask(model, "Gym")
        onNodeWithTag("task-repeat").performScrollTo().performClick()
        settle(model)
        onNodeWithTag("task-repeat-Weekly").performClick()
        settle(model)
        onNodeWithTag("task-weekday-Wed").assertIsSelected() // the time's day, not a due date's
        onNodeWithTag("task-weekday-Fri").performScrollTo().performClick()
        settle(model)
        onNodeWithTag("task-weekday-Wed").performScrollTo().performClick() // Fridays only
        settle(model)
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        val t = store.item(gym)!!
        assertEquals(Role.TASK or Role.EVENT, t.roles)
        assertEquals(20270108, t.startDate)
        assertNull(t.dueDate)
        assertEquals("FREQ=WEEKLY", t.repeatRule) // Fridays only is every week from a Friday start
        assertEquals(T_TODAY - 1, t.lastHandled)
    }

    // Review L2: on a task with a time that repeats, the due date neither restarts the repeat nor is required.
    @Test
    fun theDueDateOfATimedRepeatingTaskIsItsOwn() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val bins = timedTask("Bins", start = 20270106, due = 20270104, rule = "FREQ=WEEKLY", handled = 20270101)
        tasks(model)
        openTask(model, "Bins")
        onNodeWithTag("task-due").performTextReplacement("2027-01-07")
        press(model, "task-window-ok")
        assertEquals(20270107, store.item(bins)!!.dueDate)
        assertEquals(20270101, store.item(bins)!!.lastHandled)
        openTask(model, "Bins")
        press(model, "due-none")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertNull(store.item(bins)!!.dueDate)
        assertEquals("FREQ=WEEKLY", store.item(bins)!!.repeatRule)
        assertEquals(20270101, store.item(bins)!!.lastHandled)
    }

    // Review M3: Link, New in the window: with changes typed it asks first; Save, then the new item is made, linked and opened.
    @Test
    fun linkNewFromTheWindowAsksFirst() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val shed = id("Plan the shed")
        openTask(model, "Plan the shed")
        press(model, "task-page-2")
        // Nothing typed: made and opened at once.
        press(model, "link-new")
        press(model, "link-new-Note")
        onNodeWithTag("link-new-title").performTextReplacement("Shed sizes")
        press(model, "link-new-ok")
        val sizes = id("Shed sizes")
        assertTrue(store.linksOf(shed).any { it.other == sizes })
        assertEquals(sizes, model.selected?.id)
        assertNull(model.itemWindow) // a note opens in Notes
        // Changes typed: asked; Save writes them, then the task is made, linked and opened in its window.
        press(model, "section-Tasks")
        openTask(model, "Plan the shed")
        onNodeWithTag("task-title").performTextReplacement("Plan the big shed")
        press(model, "task-page-2")
        press(model, "link-new")
        press(model, "link-new-Task")
        onNodeWithTag("link-new-title").performTextReplacement("Buy timber")
        press(model, "link-new-ok")
        onNodeWithTag("open-ask").assertIsDisplayed()
        press(model, "open-ask-save")
        assertEquals("Plan the big shed", store.item(shed)!!.title)
        val timber = id("Buy timber")
        assertTrue(store.linksOf(shed).any { it.other == timber })
        assertEquals(timber, model.itemWindow?.item?.id)
        // Discard: the typing goes, the event is made and linked.
        press(model, "task-window-cancel")
        openTask(model, "Plan the big shed")
        onNodeWithTag("task-title").performTextReplacement("Plan nothing")
        press(model, "task-page-2")
        press(model, "link-new")
        press(model, "link-new-Event")
        onNodeWithTag("link-new-title").performTextReplacement("Delivery")
        press(model, "link-new-ok")
        press(model, "open-ask-discard")
        assertEquals("Plan the big shed", store.item(shed)!!.title)
        assertTrue(store.linksOf(shed).any { it.other == id("Delivery") })
    }

    // Review L8: the actions on several rows leave an item hidden as private alone.
    @Test
    fun severalRowActionsSkipHiddenPrivateItems() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val secret = task("Secret gift", due = T_TODAY)
        assertTrue(store.saveItem(store.item(secret)!!.apply { isPrivate = true }))
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        tasks(model)
        model.markDone(listOf(TaskTick(secret, null)))
        model.changeCategory(listOf(secret), "gifts")
        model.trashItems(listOf(secret))
        settle(model)
        val s = store.item(secret)!!
        assertFalse(s.done)
        assertNull(s.trashedAt)
        assertTrue(store.tagsOf(secret).isEmpty())
    }

    // --- Contact data (the window's phone and email merge) ---

    @Test
    fun phonesMergeAsTheDeviceMatchesThem() {
        val work = LabelledText(1, "0113 111")
        val mobile = LabelledText(3, "07700 222")
        val base = listOf(ContactEntry(0, 1, work.text, work), ContactEntry(1, 3, mobile.text, mobile))
        // Primary: the second row moved to the top.
        val current = mutableListOf(work, mobile)
        val r = mergeEntries(current, base, madePrimary(base, 1))
        assertTrue(r.changed)
        assertEquals(listOf(mobile, work), current)
        // A row changed where a sync changed the same phone: both kept.
        val synced = mutableListOf(work, LabelledText(3, "07700 999"))
        val both = mergeEntries(synced, base, listOf(base[0], base[1].copy(text = "07700 000")))
        assertTrue(both.keptBoth)
        assertEquals(listOf("0113 111", "07700 999", "07700 000"), synced.map { it.text })
        // Removed here, already gone there: done; a phone a sync added stays.
        val gone = mutableListOf(LabelledText(2, "555"))
        assertFalse(mergeEntries(gone, base, emptyList()).changed)
        assertEquals(listOf("555"), gone.map { it.text })
        // Spaces alone are no change.
        val same = mutableListOf(work, mobile)
        assertFalse(mergeEntries(same, base, listOf(base[0].copy(text = "0113 111 "), base[1])).changed)
    }

    @Test
    fun contactsSortEitherWayWithEmptyCellsLast() {
        val ids = List(3) { RecordId.random(SecureRandomSource) }
        val lines = listOf(
            ContactLine(ids[0], "Lee, Ann", "Lee", "Ann", "", "Work", false),
            ContactLine(ids[1], "Day, Bo", "Day", "Bo", "0207", "", false),
            ContactLine(ids[2], "Moss, Cy", "Moss", "Cy", "0113", "Home", false),
        )
        assertEquals(listOf(ids[1], ids[0], ids[2]), sortContacts(lines, SortState(CONTACT_NAME_COLUMN)).map { it.id })
        assertEquals(listOf(ids[2], ids[0], ids[1]), sortContacts(lines, SortState(CONTACT_NAME_COLUMN, false)).map { it.id })
        assertEquals(listOf(ids[2], ids[0], ids[1]), sortContacts(lines, SortState(2)).map { it.id }) // no category last
        assertEquals(listOf(ids[0], ids[2], ids[1]), sortContacts(lines, SortState(2, false)).map { it.id }) // ... either way
        assertEquals(setOf('D', 'L', 'M'), stripPresent(lines))
    }

    // 15.4: a problem is shown under its field, with the focus in it; untitled tasks are allowed.
    @Test
    fun aProblemIsShownUnderItsFieldAndUntitledTasksSave() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        val shed = id("Plan the shed")
        openTask(model, "Plan the shed")
        val count = store.log.slots.size
        onNodeWithTag("task-due").performTextReplacement("2026-13-40")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertIsDisplayed()
        onNodeWithTag("task-problem").assertTextEquals("Type the due date as YYYY-MM-DD")
        assertTrue(onNodeWithTag("task-problem").getBoundsInRoot().top >= onNodeWithTag("task-due").getBoundsInRoot().bottom)
        onNodeWithTag("task-due").assertIsFocused()
        assertEquals(count, store.log.slots.size)
        // Typing clears it.
        onNodeWithTag("task-due").performTextReplacement("2027-01-20")
        waitForIdle()
        onNodeWithTag("task-problem").assertDoesNotExist()
        press(model, "task-window-cancel")

        // A new task with no title is made as "(untitled)".
        val before = store.itemsWithRole(Role.TASK).toSet()
        press(model, "tool-new")
        onNodeWithTag("task-title").performTextReplacement("")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        val made = store.itemsWithRole(Role.TASK).filter { it !in before }
        assertEquals(1, made.size)
        assertEquals("", store.item(made[0])!!.title)
        assertEquals("(untitled)", displayTitle(store.item(made[0])!!))
        onNodeWithTag("row-(untitled)").assertIsDisplayed()

        // An existing task whose title is cleared still saves.
        openTask(model, "Plan the shed")
        onNodeWithTag("task-title").performTextReplacement("")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertEquals("", store.item(shed)!!.title)
    }

    // --- 15.5: the Task dialog on the new parts ---

    // Every week from the dropdown shows the weekday chips with the due date's day on; Thu too saves On days.
    @Test
    fun everyWeekShowsTheWeekdayChips() = taskStyles { skin ->
        val model = model()
        val fence = task("Paint the fence", due = 20270105) // a Tuesday
        tasks(model, skin = skin)
        openTask(model, "Paint the fence")
        onNodeWithTag("task-weekday-Tue").assertDoesNotExist()
        onNodeWithTag("task-repeat").performScrollTo().performClick()
        settle(model)
        onNodeWithTag("task-repeat-Weekly").performClick()
        settle(model)
        onNodeWithTag("task-repeat").assertTextEquals("Every week")
        for (day in listOf("Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun")) onNodeWithTag("task-weekday-$day").assertExists()
        onNodeWithTag("task-weekday-Tue").assertIsSelected()
        onNodeWithTag("task-weekday-Thu").assertIsNotSelected()
        onNodeWithTag("task-weekday-Thu").performScrollTo().performClick()
        settle(model)
        onNodeWithTag("task-weekday-Thu").assertIsSelected()
        onNodeWithTag("task-repeat").assertTextEquals("Every week") // On days shows as Every week
        press(model, "task-window-ok")
        assertEquals("FREQ=WEEKLY;BYDAY=TU,TH", store.item(fence)!!.repeatRule)
    }

    // Priority is one Tab stop: a click or Left and Right change it.
    @Test
    fun priorityByClickAndByArrowKeys() = taskStyles { skin ->
        val model = model()
        val fence = task("Paint the fence")
        assertTrue(store.saveItem(store.item(fence)!!.apply { priority = 4 }))
        tasks(model, skin = skin)
        openTask(model, "Paint the fence")
        press(model, "priority-2")
        onNodeWithTag("priority-2").assertIsSelected()
        press(model, "task-window-ok")
        assertEquals(2, store.item(fence)!!.priority)
        openTask(model, "Paint the fence")
        onNodeWithTag("priority").requestFocus()
        onNodeWithTag("priority").performKeyInput { pressKey(Key.DirectionRight) }
        settle(model)
        onNodeWithTag("priority-3").assertIsSelected()
        onNodeWithTag("priority").performKeyInput { pressKey(Key.DirectionLeft); pressKey(Key.DirectionLeft) }
        settle(model)
        onNodeWithTag("priority-1").assertIsSelected()
        onNodeWithTag("priority").performKeyInput { pressKey(Key.DirectionLeft) } // no wrap
        onNodeWithTag("priority").performKeyInput { pressKey(Key.DirectionRight) }
        settle(model)
        onNodeWithTag("priority-2").assertIsSelected()
        press(model, "task-window-ok")
        assertEquals(2, store.item(fence)!!.priority)
    }

    // Only the body scrolls: the last of 12 subtasks is reached while the footer stays on screen.
    @Test
    fun manySubtasksScrollInTheBodyWhileTheFooterStays() = taskStyles { skin ->
        val model = model()
        val fence = task("Paint the fence")
        for (n in 1..12) assertTrue(store.addSubtask(fence, task("Step $n")))
        tasks(model, skin = skin)
        openTask(model, "Paint the fence")
        val window = onRoot().getBoundsInRoot()
        val footer = onNodeWithTag("task-window-footer").getBoundsInRoot()
        assertTrue(footer.bottom <= window.bottom, "footer ${footer.bottom} in ${window.bottom}")
        onNodeWithTag("subtask-Step 12").performScrollTo().assertIsDisplayed()
        val last = onNodeWithTag("subtask-Step 12").getBoundsInRoot()
        assertTrue(last.bottom <= footer.top, "the last subtask ${last.bottom} above the footer ${footer.top}")
        assertEquals(footer, onNodeWithTag("task-window-footer").getBoundsInRoot())
        onNodeWithTag("task-window-ok").assertIsDisplayed()
    }

    // The header (type line, title box), the tabs with the Note dot and the Links count, Ctrl+Tab, and the Note box filling the body.
    @Test
    fun theTaskDialogsHeaderAndTabs() = taskStyles { skin ->
        val model = model()
        tasks(model, skin = skin)
        press(model, "tool-new")
        onNodeWithTag("task-window-type").assertTextEquals("New task")
        onNodeWithTag("task-title").assertIsFocused()
        onNodeWithTag("task-delete").assertDoesNotExist()
        onNodeWithTag("task-page-1-badge", useUnmergedTree = true).assertDoesNotExist()
        onNodeWithTag("task-page-2-badge", useUnmergedTree = true).assertDoesNotExist()
        press(model, "task-window-cancel")
        openTask(model, "Plan the shed")
        onNodeWithTag("task-window-type").assertTextEquals("Task")
        onNodeWithTag("task-title").assertTextEquals("Plan the shed")
        onNodeWithTag("task-delete").assertIsDisplayed()
        onNodeWithTag("task-title").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Tab) } }
        settle(model)
        onNodeWithTag("task-page-1").assertIsSelected()
        val body = onNodeWithTag("task-body").getBoundsInRoot()
        val footer = onNodeWithTag("task-window-footer").getBoundsInRoot()
        assertTrue(body.bottom - body.top > 300.dp, "the note box is ${body.bottom - body.top} high")
        assertTrue(body.bottom <= footer.top)
        onNodeWithTag("task-body").performTextReplacement("Measure first")
        settle(model)
        onNodeWithTag("task-page-1-badge", useUnmergedTree = true).assertExists()
        press(model, "task-page-2")
        press(model, "link-existing")
        press(model, "link-tab-Tasks")
        onNodeWithTag("hit-Order gravel").performScrollTo().performClick()
        settle(model)
        onNodeWithTag("task-page-2-badge", useUnmergedTree = true).assertTextEquals("2") // with the note the tidy split it from
    }

    // 15.5: text the Task dialog draws on its groups (Native: the sidebar fill over the background) reads at 4.5:1.
    @Test
    fun theTaskDialogsTextHasEnoughContrast() {
        val problems = mutableListOf<String>()
        for (skin in listOf(LightSkin, org.crosspda.hub.desktop.ui.skin.DarkSkin, NativeLightSkin, org.crosspda.hub.desktop.ui.skin.NativeDarkSkin)) {
            val c = skin.colors
            val group = if (skin.style == org.crosspda.hub.desktop.ui.skin.SkinStyle.Fluent) c.sidebar.compositeOver(c.background) else c.background
            val pairs = mapOf(
                "link in a group (parent, subtasks)" to contrastRatio(c.link, group),
                "hint and next due in a group" to contrastRatio(c.secondary, group),
                "problem text in a group" to contrastRatio(legibleText(c.today, c.background, c), group),
                "tab count" to contrastRatio(c.secondary, c.background),
                "linked item's kind and title" to contrastRatio(c.link, c.background),
                "title" to contrastRatio(c.text, c.background),
            )
            for ((what, r) in pairs) if (r < 4.5) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // 15.5 review: the category is the device's and the Agenda's first tag (nameBefore: UTF-8 bytes), not a case-insensitive sort.
    @Test
    fun theCategoryFollowsTheDevicesOrder() {
        // É is C3 89 and é C3 A9: "Ébc" comes first, though a case-insensitive sort would put "éa" first.
        assertEquals("Ébc", org.crosspda.hub.desktop.ui.panels.categoryOf(listOf("éa", "Ébc")))
        assertTrue(nameBefore("Ébc", "éa") < 0)
        assertEquals("apple", org.crosspda.hub.desktop.ui.panels.categoryOf(listOf("Home", "apple")))
        assertNull(org.crosspda.hub.desktop.ui.panels.categoryOf(emptyList()))
    }

    // 15.5 review: a name left typed in the "+ Tag" box is added when the box loses the focus, and by Save.
    @Test
    fun aTypedTagIsKeptOnLeavingTheBoxAndOnSave() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val fence = task("Paint the fence")
        tasks(model)
        openTask(model, "Paint the fence")
        onNodeWithTag("tag-input").performScrollTo().performClick()
        onNodeWithTag("tag-input").performTextInput("Shed")
        onNodeWithTag("task-title").performClick() // the focus leaves the box
        settle(model)
        onNodeWithTag("tag-Shed").assertExists()
        onNodeWithTag("tag-input").assertTextEquals("")
        // Typed and saved straight away (Save takes no focus).
        onNodeWithTag("tag-input").performScrollTo().performClick()
        onNodeWithTag("tag-input").performTextInput("Paint")
        onNodeWithTag("task-window-ok").performClick()
        settle(model)
        onNodeWithTag("task-window").assertDoesNotExist()
        assertEquals(listOf("Paint", "Shed"), tagNames(fence))
        // Ctrl+Enter in the box saves it too.
        openTask(model, "Paint the fence")
        onNodeWithTag("tag-input").performScrollTo().performClick()
        onNodeWithTag("tag-input").performTextInput("Weekend")
        onNodeWithTag("tag-input").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Enter) } }
        settle(model)
        onNodeWithTag("task-window").assertDoesNotExist()
        assertEquals(listOf("Paint", "Shed", "Weekend"), tagNames(fence))
    }

    // 15.5 review: on a tall window the body stops near the mock-up's height, the same on every tab, and the note fills it.
    @Test
    fun theBodyIsCappedOnATallWindow() = taskStyles(Size(1100f, 1300f)) { skin ->
        val model = model()
        tasks(model, skin = skin)
        openTask(model, "Order gravel")
        fun height(tag: String) = onNodeWithTag(tag).getBoundsInRoot().let { it.bottom - it.top }
        val taskTab = height("task-window-body")
        assertTrue(taskTab <= DIALOG_FILL_BODY.dp, "the body is $taskTab high")
        press(model, "task-page-2")
        assertEquals(taskTab, height("task-window-body"))
        press(model, "task-page-1")
        assertEquals(taskTab, height("task-window-body"))
        assertTrue(height("task-body") > taskTab - 60.dp, "the note box is ${height("task-body")} of $taskTab")
    }

    // 15.5 review: the priority switch is named to screen readers; a value outside 1-5 (the store refuses it, BadPriority,
    // so only a record from elsewhere has one) shows as the nearest: see FormTest.aOneStopSwitchWithNothingChosen.
    @Test
    fun thePrioritySwitchIsNamed() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        tasks(model)
        openTask(model, "Order gravel")
        onNodeWithTag("priority").assertContentDescriptionEquals("Priority")
    }

    // --- 15.6: subtasks in the draft ---

    /** A private parent in Orchard, tagged Fencing, with Buy posts (done) and Dig holes under it. */
    private fun fenceWithSubtasks(): Triple<RecordId, RecordId, RecordId> {
        val orchard = store.createNotebook("Orchard")!!
        val fence = task("Mend the fence", category = "Fencing")
        clock.now += 1000
        assertTrue(store.saveItem(store.item(fence)!!.apply { notebook = orchard; isPrivate = true }))
        val posts = task("Buy posts", done = true)
        val holes = task("Dig holes")
        assertTrue(store.addSubtask(fence, posts))
        assertTrue(store.addSubtask(fence, holes))
        return Triple(fence, posts, holes)
    }

    private fun ComposeUiTest.tickHolesAndAddPosts(model: AppModel) {
        openTask(model, "Mend the fence")
        onNodeWithTag("subtask-Dig holes-tick").performScrollTo().performClick()
        onNodeWithTag("subtask-add").performScrollTo().performClick()
        onNodeWithTag("subtask-add").performTextInput("Order posts")
        onNodeWithTag("subtask-add").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        onNodeWithTag("subtask-new-0").assertTextEquals("Order posts")
        onNodeWithTag("subtask-add").assertTextEquals("")
    }

    // Ticks and added subtasks wait for Save: Cancel drops them; Esc asks first and Discard drops them; Save writes them after the task.
    @Test
    fun subtaskTicksAndNewSubtasksAreSavedWithSave() = taskStyles { skin ->
        val model = model()
        val (fence, posts, holes) = fenceWithSubtasks()
        tasks(model, skin = skin)
        val count = store.log.slots.size
        tickHolesAndAddPosts(model)
        press(model, "task-window-cancel")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertEquals(count, store.log.slots.size)
        assertFalse(store.item(holes)!!.done)
        assertEquals(listOf(posts, holes), store.subtasks(fence))

        tickHolesAndAddPosts(model)
        onNodeWithTag("task-title").performKeyInput { pressKey(Key.Escape) }
        settle(model)
        onNodeWithTag("task-window-ask-save").assertIsDisplayed()
        press(model, "task-window-ask-discard")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertEquals(count, store.log.slots.size)

        tickHolesAndAddPosts(model)
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertTrue(store.item(holes)!!.done)
        val subs = store.subtasks(fence)
        assertEquals(3, subs.size)
        assertEquals(listOf(posts, holes), subs.take(2))
        val made = store.item(subs.last())!!
        assertEquals("Order posts", made.title)
        assertEquals(store.item(fence)!!.notebook, made.notebook)
        assertTrue(made.isPrivate)
        assertEquals(listOf("Fencing"), tagNames(made.id))
        // The parent's details pane.
        press(model, "row-Mend the fence")
        onNodeWithText("2 of 3 done").assertExists()
    }

    // A repeating subtask has no tick box; the parent row keeps Remove from parent and Undo.
    @Test
    fun aRepeatingSubtaskHasNoTickBox() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val (fence, _, _) = fenceWithSubtasks()
        assertTrue(store.addSubtask(fence, task("Oil the hinges", due = 20270105, rule = "FREQ=WEEKLY")))
        tasks(model)
        openTask(model, "Mend the fence")
        onNodeWithTag("subtask-Oil the hinges").assertExists()
        onNodeWithTag("subtask-Oil the hinges-tick").assertDoesNotExist()
        onNodeWithTag("subtask-Dig holes-tick").assertExists()
        press(model, "task-window-cancel")
        openTask(model, "Dig holes")
        press(model, "parent-remove")
        onNodeWithTag("parent-removed").assertIsDisplayed()
        press(model, "parent-keep")
        onNodeWithTag("parent-remove").assertIsDisplayed()
    }

    // A sync changing a subtask's title while the window is open: Save writes the tick and keeps the synced title.
    @Test
    fun aSyncedSubtaskTitleIsKept() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val (_, _, holes) = fenceWithSubtasks()
        tasks(model)
        openTask(model, "Mend the fence")
        onNodeWithTag("subtask-Dig holes-tick").performScrollTo().performClick()
        settle(model)
        clock.now += 1000
        assertTrue(store.saveItem(store.item(holes)!!.apply { title = "Dig four holes" }))
        model.reload()
        settle(model)
        // The window keeps the rows it opened with; Save writes only the tick, never the title.
        press(model, "task-window-ok")
        val after = store.item(holes)!!
        assertEquals("Dig four holes", after.title)
        assertTrue(after.done)
    }

    // Text left in the Add subtask box is added by Save.
    @Test
    fun aTypedSubtaskIsAddedBySave() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val (fence, _, _) = fenceWithSubtasks()
        tasks(model)
        openTask(model, "Mend the fence")
        onNodeWithTag("subtask-add").performScrollTo().performClick()
        onNodeWithTag("subtask-add").performTextInput("Stain it")
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertEquals("Stain it", store.item(store.subtasks(fence).last())!!.title)
    }

    // A subtask ticked in the window but deleted on another copy meanwhile is left alone and said; the rest of the Save goes on.
    @Test
    fun aTickedSubtaskDeletedElsewhereIsLeftAlone() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val (fence, posts, holes) = fenceWithSubtasks()
        tasks(model)
        openTask(model, "Mend the fence")
        onNodeWithTag("subtask-Dig holes-tick").performScrollTo().performClick()
        onNodeWithTag("subtask-Buy posts-tick").performScrollTo().performClick() // unticked
        settle(model)
        assertTrue(store.trashItem(holes))
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        // Said, without stopping the rest (15.6 review).
        assertEquals("1 subtask tick not saved: it was changed on another copy", model.editError)
        assertFalse(store.item(posts)!!.done)
        assertEquals(listOf(posts), store.subtasks(fence).filter { store.item(it)!!.trashedAt == null })
    }

    // 15.6 review: ticking the last open subtask while adding one in the same Save offers nothing (the new one is still open).
    @Test
    fun tickingTheLastOpenSubtaskWhileAddingOneOffersNothing() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val (fence, _, holes) = fenceWithSubtasks()
        tasks(model)
        tickHolesAndAddPosts(model)
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertDoesNotExist()
        assertTrue(store.item(holes)!!.done)
        assertEquals(3, store.subtasks(fence).size)
        assertNull(model.parentOffer)
        onNodeWithTag("parent-offer").assertDoesNotExist()
        // Without a new one, the last tick still offers the parent, as the done box does.
        openTask(model, "Order posts")
        press(model, "task-done")
        press(model, "task-window-ok")
        assertEquals("Mend the fence", model.parentOffer?.title)
    }

    // 15.6 review: text typed in Add subtask or + Tag counts as a change: Esc asks first, and Discard drops it.
    @Test
    fun typedBoxTextMakesEscAsk() = runSkikoComposeUiTest(size = T_WINDOW) {
        val model = model()
        val (fence, posts, holes) = fenceWithSubtasks()
        tasks(model)
        for (box in listOf("subtask-add", "tag-input")) {
            openTask(model, "Mend the fence")
            onNodeWithTag(box).performScrollTo().performClick()
            onNodeWithTag(box).performTextInput("Stain")
            onNodeWithTag("task-title").performKeyInput { pressKey(Key.Escape) }
            settle(model)
            onNodeWithTag("task-window-ask-save").assertIsDisplayed()
            press(model, "task-window-ask-discard")
            onNodeWithTag("task-window").assertDoesNotExist()
        }
        assertEquals(listOf(posts, holes), store.subtasks(fence))
        assertEquals(listOf("Fencing"), tagNames(fence))
        // Nothing typed: Esc closes at once.
        openTask(model, "Mend the fence")
        onNodeWithTag("task-title").performKeyInput { pressKey(Key.Escape) }
        settle(model)
        onNodeWithTag("task-window").assertDoesNotExist()
    }

    // 15.10 (mock-up view j): the details pane in the dialog's groups, with Edit... next to Hide details.
    @Test
    fun theDetailsPaneReadsTheTaskAndEditOpensItsDialog() = taskStyles { skin ->
        val model = model()
        val fence = task("Fix fence", due = 20270112, category = "Home")
        assertTrue(store.addSubtask(fence, task("Buy posts")))
        assertTrue(store.addSubtask(fence, task("Dig holes", done = true)))
        tasks(model, skin = skin)
        // Nothing picked: the pane says so and Edit... is greyed.
        assertNull(model.selected)
        onNodeWithTag("task-details-title").assertTextEquals("No task picked")
        onNodeWithTag("task-details-edit").assertIsNotEnabled()
        press(model, "row-Fix fence")
        onNodeWithTag("task-details-type").assertTextEquals("Task \u00B7 Home")
        for (g in listOf("status", "when", "subtasks", "organise")) onNodeWithTag("task-details-$g").assertExists()
        onNodeWithTag("task-details-tag-Home").assertExists()
        onNodeWithTag("task-details-subtasks-done").assertTextEquals("1 of 2 done")
        // The checklist is read only: a click on a tick changes nothing.
        // A disabled checkbox to screen readers, its state readable.
        onNodeWithTag("task-details-subtask-Buy posts-tick").assertIsOff().assertIsNotEnabled()
        onNodeWithTag("task-details-subtask-Dig holes-tick").assertIsOn().assertIsNotEnabled()
        onNodeWithTag("task-details-subtask-Buy posts-tick").performClick()
        settle(model)
        assertFalse(store.item(id("Buy posts"))!!.done)
        // Edit... opens the picked row's dialog, during a sync too (the dialog opens then, as with a double click).
        model.syncRunning = true
        settle(model)
        onNodeWithTag("task-details-edit").assertIsEnabled()
        model.syncRunning = false
        settle(model)
        press(model, "task-details-edit")
        onNodeWithTag("task-window").assertIsDisplayed()
        assertEquals(fence, model.itemWindow?.item?.id)
        model.closeWindow()
        settle(model)
        // A subtask's line opens it: picked, in its own dialog, which takes the keys while open.
        press(model, "task-details-subtask-Buy posts")
        assertEquals(id("Buy posts"), model.selected?.id)
        assertEquals(id("Buy posts"), model.itemWindow?.item?.id)
        model.closeWindow()
        settle(model)
        onNodeWithTag("task-window").assertDoesNotExist()
        // Ctrl+D hides the pane and brings it back.
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.D) } }
        settle(model)
        onNodeWithTag("task-details").assertDoesNotExist()
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.D) } }
        settle(model)
        onNodeWithTag("task-details").assertIsDisplayed()
    }

    // 15.10: the details panes' text on their sidebar fill reads at 4.5:1.
    @Test
    fun theDetailsPanesTextHasEnoughContrast() {
        val problems = mutableListOf<String>()
        for (skin in listOf(LightSkin, org.crosspda.hub.desktop.ui.skin.DarkSkin, NativeLightSkin, org.crosspda.hub.desktop.ui.skin.NativeDarkSkin)) {
            val c = skin.colors
            val pane = c.sidebar.compositeOver(c.background)
            val pairs = mapOf(
                "labels, type line, note, dates" to contrastRatio(c.secondary, pane),
                "values and group titles" to contrastRatio(c.text, pane),
                "linked items and subtasks" to contrastRatio(c.link, pane),
            )
            // A read-only subtask's tick (a mark, 3:1): the background colour on the secondary fill.
            val tick = contrastRatio(c.background, c.secondary)
            if (tick < 3.0) problems += "${skin.name}: read-only tick is ${"%.2f".format(tick)}:1"
            for ((what, r) in pairs) if (r < 4.5) problems += "${skin.name}: $what is ${"%.2f".format(r)}:1"
        }
        assertTrue(problems.isEmpty(), problems.joinToString("\n"))
    }

    // 15.11: every control in the Task dialog, on every tab, has a role (or is a text box) and a name for screen readers.
    @Test
    fun everyControlInTheTaskDialogHasARoleAndAName() = taskStyles { skin ->
        val model = model()
        val fence = task("Fix fence", due = 20270112, category = "Home")
        assertTrue(store.addSubtask(fence, task("Buy posts")))
        assertTrue(store.saveItem(store.item(fence)!!.apply { body = "Measure twice." }))
        tasks(model, skin = skin)
        openTask(model, "Fix fence")
        val problems = mutableListOf<String>()
        // At least this many controls on each tab: title, tab row, close, footer and the tab's own (a check that the walk saw the dialog).
        val least = listOf(20, 7, 7)
        for (page in 0..2) {
            press(model, "task-page-$page")
            val check = controlProblems("task-window")
            assertTrue(check.visited >= least[page], "tab $page: only ${check.visited} controls seen")
            problems += check.problems.map { "tab $page: $it" }
        }
        assertTrue(problems.isEmpty(), problems.distinct().joinToString("\n"))
    }

    // 15.11: Tab reaches every control of the Task tab in reading order and comes back to the title;
    // the focused control shows its outline; Enter and Space work the focused chip and box.
    @Test
    fun theKeyboardReachesEveryControlInOrderAndShowsWhereItIs() = taskStyles { skin ->
        val model = model()
        val fence = task("Fix fence", due = 20270112, category = "Home")
        assertTrue(store.addSubtask(fence, task("Buy posts")))
        tasks(model, skin = skin)
        openTask(model, "Fix fence")
        val order = listOf(
            "task-title", "task-page", "task-done", "priority", "task-due", "task-due-pick", "due-today", "due-tomorrow", "due-week",
            "due-none", "task-repeat", "task-time-add", "subtask-Buy posts-tick", "subtask-Buy posts", "subtask-add",
            "tag-remove-Home", "tag-input", "project-add", "private", "task-delete", "task-window-cancel", "task-window-ok", "task-title",
        )
        val seen = mutableListOf(focusedTag())
        repeat(order.size - 1) {
            tab()
            seen += focusedTag()
        }
        assertEquals<List<String?>>(order, seen)
        // The outline: Cancel drawn differently with the focus than without it.
        repeat(order.indexOf("task-window-cancel")) { tab() }
        assertEquals("task-window-cancel", focusedTag())
        val focused = onNodeWithTag("task-window-cancel").captureToImage().toPixelMap()
        tab()
        val unfocused = onNodeWithTag("task-window-cancel").captureToImage().toPixelMap()
        assertTrue((0 until focused.width).any { x -> (0 until focused.height).any { y -> focused[x, y] != unfocused[x, y] } }, "no focus outline")
        // Enter on the focused Today chip sets the due date; Space ticks the focused Done box.
        repeat(order.indexOf("due-today") + 1) { tab() } // from Save round to the title, then on
        assertEquals("due-today", focusedTag())
        onRoot().performKeyInput { pressKey(Key.Enter) }
        settle(model)
        onNodeWithTag("task-due").assertTextEquals("2027-01-05")
        tabTo("task-done")
        onRoot().performKeyInput { pressKey(Key.Spacebar) }
        settle(model)
        onNodeWithTag("task-done").assertIsOn()
    }

    // 15.11 review: the outline is for the keyboard. A mouse click on a chip or button, or a mouse pick from a
    // dropdown (whose button gets the focus back in code), shows none; Tab then shows it.
    @Test
    fun theFocusOutlineShowsOnlyAfterTheKeyboard() = taskStyles { skin ->
        val model = model()
        task("Fix fence", due = 20270112)
        tasks(model, skin = skin)
        openTask(model, "Fix fence")
        fun look(tag: String) = onNodeWithTag(tag).captureToImage().toPixelMap().let { m -> (0 until m.width).flatMap { x -> (0 until m.height).map { y -> m[x, y] } } }
        // The repeat dropdown picked with the mouse: its button has the focus again, with no outline.
        press(model, "task-repeat")
        press(model, "task-repeat-Weekly")
        assertEquals("task-repeat", focusedTag())
        val pickedLook = look("task-repeat")
        // Tab then Shift+Tab back onto it: the outline shows.
        tab()
        onRoot().performKeyInput { withKeyDown(Key.ShiftLeft) { pressKey(Key.Tab) } }
        waitForIdle()
        assertEquals("task-repeat", focusedTag())
        assertTrue(look("task-repeat") != pickedLook, "Tab shows the outline")
        // A mouse click on a chip gives it the focus, with no outline; Tab away and back shows it.
        press(model, "due-today")
        assertEquals("due-today", focusedTag())
        val clicked = look("due-today")
        tab()
        onRoot().performKeyInput { withKeyDown(Key.ShiftLeft) { pressKey(Key.Tab) } }
        waitForIdle()
        assertEquals("due-today", focusedTag())
        assertTrue(look("due-today") != clicked, "the chip's outline shows after Tab")
        press(model, "due-today")
        assertEquals(clicked, look("due-today"), "a click hides it again")
    }
}
