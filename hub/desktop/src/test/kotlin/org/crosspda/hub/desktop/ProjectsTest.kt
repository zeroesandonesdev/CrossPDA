package org.crosspda.hub.desktop

import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertContentDescriptionContains
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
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
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.sync.HubSession
import org.crosspda.hub.sync.HubSync
import org.crosspda.hub.store.WallClock
import org.crosspda.hub.store.setDone
import java.io.File
import java.nio.file.Files
import java.time.ZoneId
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

private class ProjectClock(var now: Long = 1_798_804_800_000) : WallClock {
    override fun nowMs() = now
}

private const val P_TODAY = 20270105
private val P_ZONE: ZoneId = ZoneId.of("UTC")

/** The narrowest window the hub allows (Main.kt minimumWindowSize: 960 x 600). */
private val P_NARROW = Size(960f, 600f)

/**
 * The hub's Projects screen (pim-projects 6.1, 6.2): the project list, the
 * project page as one list of sections, Link New and Existing, over a
 * fresh store.
 */
@OptIn(ExperimentalTestApi::class)
class ProjectsTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private lateinit var store: PimStore
    private val clock = ProjectClock()

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        deleteFolders(folders)
    }

    private fun openStore(): PimStore {
        val dir = Files.createTempDirectory("hub-projects").toFile().also { folders += it }
        store = PimStore(JvmFiles(), clock, SecureRandomSource, dir.path).also {
            assertNotEquals(Log.OpenStatus.Failed, it.open().log.status)
        }
        return store
    }

    private fun model(): AppModel {
        openStore()
        return AppModel(store, Any(), null, today = { P_TODAY }, nowMs = { clock.now }, zone = { P_ZONE }).also { models += it }
    }

    private fun make(item: Item): RecordId {
        assertTrue(store.createItem(item), "${store.lastError}")
        return item.id
    }

    private fun project(title: String, target: Int? = null, start: Int? = null) =
        make(Item(title = title, roles = Role.PROJECT, projectTarget = target, projectStart = start))

    private fun task(title: String, due: Int? = null, done: Boolean = false, priority: Int = 3): RecordId {
        val t = Item(title = title, roles = Role.TASK, dueDate = due, priority = priority)
        if (done) setDone(t, true, clock.now)
        return make(t)
    }

    private fun event(title: String, date: Int, start: Int? = 9 * 60, rule: String = ""): RecordId {
        val e = Item(title = title, roles = Role.EVENT, startDate = date, startTime = start, endTime = start?.let { it + 60 }, repeatRule = rule)
        if (start == null) e.allDay = true
        return make(e)
    }

    private fun join(member: RecordId, project: RecordId) = assertTrue(store.addToProject(member, project))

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

    private fun ComposeUiTest.projects(model: AppModel) {
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        press(model, "section-Projects")
    }

    // --- The list (6.1) ---

    // D18: target date (none last), then title ignoring case, then the exact title, then ID; Look up uses the store's search.
    @Test
    fun theListIsSortedByTargetThenTitle() {
        openStore()
        val noTarget = project("Attic")
        val later = project("Kitchen", target = 20270601)
        val sooner = project("bathroom", target = 20270301)
        val same = project("Garden", target = 20270301)
        val upper = project("Shed")
        val lower = project("shed")
        assertTrue(store.trashItem(project("Old", target = 20270101)))
        val lines = projectLines(store, "")
        assertEquals(listOf(sooner, same, later, noTarget, upper, lower), lines.map { it.id })
        assertEquals("Target: 1 Mar 2027", lines[0].targetText)
        assertEquals("No target", lines[3].targetText)
        assertEquals(listOf(later), projectLines(store, "kitch").map { it.id })
    }

    // 6.1: the rail entry between Notes and Sync, the list, the page beside it, and Find focusing Look up.
    @Test
    fun theProjectsScreenListsProjectsAndShowsThePage() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        project("Kitchen", target = 20270601)
        project("Bathroom", target = 20270301, start = 20270110)
        projects(model)
        assertEquals(Section.Projects, model.section)
        onNodeWithTag("section-Projects").assertIsDisplayed()
        onNodeWithTag("project-row-Bathroom").assertIsDisplayed()
        onNodeWithTag("project-row-Kitchen").assertIsDisplayed()
        // The first project shows until another is picked.
        onNodeWithTag("project-title").assertTextEquals("Bathroom")
        onNodeWithTag("project-dates").assertTextContains("Start: 10 Jan 2027", substring = true).assertTextContains("Target: 1 Mar 2027", substring = true)
        press(model, "project-row-Kitchen")
        onNodeWithTag("project-title").assertTextEquals("Kitchen")
        onNodeWithTag("project-dates").assertTextContains("Start: No date", substring = true)
        onNodeWithTag("divider-project-list").assertExists()
        onNodeWithTag("status-position").assertTextEquals("2 of 2 projects")
        // Find (Ctrl+F) puts the focus in Look up.
        onNodeWithTag("project-row-Kitchen").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.F) } }
        settle(model)
        onNodeWithTag("project-lookup").performTextInput("bath")
        settle(model)
        assertEquals(listOf("Bathroom"), model.projectLines.map { it.title })
    }

    // 6.1: New project names it in the list; the toolbar's New asks the same; it is selected once made.
    @Test
    fun newProjectIsNamedAndSelected() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        projects(model)
        onNodeWithTag("project-none").assertTextContains("No projects yet", substring = true)
        press(model, "new-project")
        onNodeWithTag("new-project-title").assertIsFocused().performTextInput("Garage")
        press(model, "new-project-ok")
        onNodeWithTag("project-title").assertTextEquals("Garage")
        val made = store.item(store.itemsWithRole(Role.PROJECT).single())!!
        assertEquals(RecordId.ZERO, made.notebook) // in no notebook (D4)
        assertNull(made.projectTarget)
        press(model, "tool-new")
        onNodeWithTag("new-project-title").assertIsFocused().performTextInput("Loft")
        onNodeWithTag("new-project-title").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        onNodeWithTag("project-title").assertTextEquals("Loft")
        onNodeWithTag("new-project-title").assertDoesNotExist()
        // Coming back to the screen doesn't open the box again; a New pressed later does.
        press(model, "section-Tasks")
        press(model, "section-Projects")
        onNodeWithTag("new-project-title").assertDoesNotExist()
        press(model, "tool-new")
        onNodeWithTag("new-project-title").assertIsFocused()
        press(model, "new-project-cancel")
        onNodeWithTag("new-project-title").assertDoesNotExist()
    }

    // D14: Delete asks first, naming the members that stay; only the project goes to the Trash.
    @Test
    fun deleteAsksAndKeepsTheMembers() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen")
        val t1 = task("Tiles")
        join(t1, p)
        join(task("Grout", done = true), p)
        join(make(Item(title = "Sizes", roles = Role.NOTE)), p)
        projects(model)
        press(model, "tool-delete")
        onNodeWithTag("project-delete-title").assertTextEquals("Move \"Kitchen\" to the Trash?")
        onNodeWithTag("project-delete-kept").assertTextEquals("Its 2 tasks and 1 note stay.")
        press(model, "project-delete-no")
        assertNull(store.item(p)!!.trashedAt)
        press(model, "tool-delete")
        press(model, "project-delete-yes")
        assertNotNull(store.item(p)!!.trashedAt)
        assertNull(store.item(t1)!!.trashedAt)
        onNodeWithTag("project-none").assertExists()
    }

    // --- The page (6.2) ---

    // D9, D17, D18: the sections in order, open tasks by the member rule, events upcoming then Earlier,
    // notes newest first, contacts by last name; the counts Delete names include done tasks.
    @Test
    fun thePageListsTheSectionsByTheDevicesRules() {
        openStore()
        val p = project("Kitchen")
        val later = task("Order tiles", due = 20270120)
        val sooner = task("Measure", due = 20270110)
        val noDue = task("Pick colour")
        val done = task("Buy paint", done = true)
        val sub = task("Count boxes")
        assertTrue(store.addSubtask(later, sub))
        // A member whose parent is not: listed at the top level, with its own subtasks.
        val outside = task("House jobs")
        val inner = task("Fix tap")
        assertTrue(store.addSubtask(outside, inner))
        for (t in listOf(later, sooner, noDue, done, inner)) join(t, p)
        val past = event("Survey", 20261201)
        val next = event("Delivery", 20270201)
        val soon = event("Fitter", 20270108, start = null)
        val weekly = event("Weekly call", 20261103, rule = "FREQ=WEEKLY")
        for (e in listOf(past, next, soon, weekly)) join(e, p)
        clock.now += 1000
        val oldNote = make(Item(title = "Old sizes", roles = Role.NOTE))
        clock.now += 1000
        val newNote = make(Item(title = "New sizes", roles = Role.NOTE))
        val smith = make(Item(title = "Ann Smith", roles = Role.CONTACT, firstName = "Ann", lastName = "Smith"))
        val jones = make(Item(title = "Bob Jones", roles = Role.CONTACT, firstName = "Bob", lastName = "Jones"))
        for (x in listOf(oldNote, newNote, smith, jones)) join(x, p)

        val page = assertNotNull(projectPage(store, p, P_TODAY, P_ZONE))
        assertEquals(listOf(sooner, later, sub, inner, noDue), page.tasks.map { it.id })
        assertEquals(1, page.tasks.first { it.id == sub }.depth)
        assertEquals(0, page.tasks.first { it.id == inner }.depth)
        // Today is Tuesday 5 January: the weekly call's next date is today.
        assertEquals(listOf(weekly, soon, next, past), page.events.map { it.id })
        assertEquals(listOf("5 Jan 09:00", "8 Jan", "1 Feb 09:00", "Earlier"), page.events.map { it.detail })
        assertEquals(listOf(newNote, oldNote), page.notes.map { it.id })
        assertEquals(listOf(jones, smith), page.contacts.map { it.id })
        assertEquals(listOf("Jones, Bob", "Smith, Ann"), page.contacts.map { it.title })
        assertEquals(listOf(5, 4, 2, 2), page.kept)
        assertFalse(page.empty)
        assertEquals("Its 5 tasks, 4 events, 2 notes and 2 contacts stay.", projectDeleteText(page))
        assertTrue(assertNotNull(projectPage(store, project("Empty"), P_TODAY, P_ZONE)).empty)
        assertNull(projectPage(store, newNote, P_TODAY, P_ZONE))
    }

    // D17 (PimList.cpp memberTaskRows): a member below the depth limit is listed at the top level; No project leaves members
    // and their subtasks out.
    @Test
    fun theMemberRuleListsEveryOpenMember() {
        openStore()
        val a = task("A")
        val b = task("B")
        val c = task("C")
        val d = task("D")
        assertTrue(store.addSubtask(a, b))
        assertTrue(store.addSubtask(b, c))
        assertTrue(store.addSubtask(c, d))
        val other = task("Other")
        val members = setOf(a, d)
        val lines = taskLines(store, TaskView(show = TaskShow.Open, order = TaskOrder.DuePriority), P_TODAY, members = members)
        // A with B and C under it (two levels), then D, which the depth limit would hide, at the top.
        assertEquals(listOf(a to 0, b to 1, c to 2, d to 0), lines.map { it.id to it.depth })
        // No project: every task with a member at or above it (up to the depth limit) is left out, so only Other stays.
        val none = taskLines(store, TaskView(), P_TODAY, members = members, excludeMembers = true)
        assertEquals(listOf(other to 0), none.map { it.id to it.depth })
    }

    // The device's inProjectTasks: a done subtask doesn't hide its open subtask from the project,
    // and No project leaves out a member's whole tree while keeping the non-member above it.
    @Test
    fun aMembersGrandchildIsInTheProject() {
        openStore()
        val m = task("M")
        val s = task("S", done = true)
        val g = task("G")
        assertTrue(store.addSubtask(m, s))
        assertTrue(store.addSubtask(s, g))
        val members = setOf(m)
        val open = taskLines(store, TaskView(show = TaskShow.Open, order = TaskOrder.DuePriority), P_TODAY, members = members)
        // S is done, so G (two levels below M) goes to the top level (by title, as neither has a date).
        assertEquals(listOf(g to 0, m to 0), open.map { it.id to it.depth })
        val top = task("Top")
        val inner = task("Inner")
        val under = task("Under")
        assertTrue(store.addSubtask(top, inner))
        assertTrue(store.addSubtask(inner, under))
        val none = taskLines(store, TaskView(), P_TODAY, members = setOf(m, inner), excludeMembers = true)
        // Top stays without Inner (a member) and Under (in the project through Inner); M, S and G are all out.
        assertEquals(listOf(top to 0), none.map { it.id to it.depth })
        assertEquals(true, inProjectTasks(store, setOf(m), g))
        assertEquals(false, inProjectTasks(store, setOf(inner), top))
    }

    // 6.2: the page at the 960 dp minimum width; type marks, a task ticking in place, empty sections left out,
    // Remove from project on a row's right click, and the empty project's text.
    @Test
    fun thePageShowsRowsWithTheirMarks() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen")
        val tiles = task("Order tiles", due = 20270120)
        join(tiles, p)
        val note = make(Item(title = "Sizes", roles = Role.NOTE))
        join(note, p)
        projects(model)
        onNodeWithTag("project-section-Tasks").assertTextEquals("Tasks (1)")
        onNodeWithTag("project-section-Notes").assertTextEquals("Notes (1)")
        onNodeWithTag("project-section-Events").assertDoesNotExist()
        onNodeWithTag("project-section-Contacts").assertDoesNotExist()
        onNodeWithTag("member-Order tiles").assertIsDisplayed().assertTextContains("20 Jan", substring = true)
        onNodeWithTag("member-Sizes").assertIsDisplayed()
        press(model, "member-check-Order tiles")
        assertTrue(store.item(tiles)!!.done)
        onNodeWithTag("project-section-Tasks").assertDoesNotExist()
        onNodeWithTag("member-Sizes").performMouseInput { rightClick() }
        waitForIdle()
        onNodeWithText("Remove from project").performClick()
        settle(model)
        assertTrue(store.projectsOf(note).isEmpty())
        assertNull(store.item(note)!!.trashedAt)
        onNodeWithTag("project-empty").assertTextEquals("Nothing in this project yet")
        onNodeWithTag("project-empty-hint").assertTextContains("Link", substring = true)
    }

    // 6.2: Link, New makes the item in the project (a task opens over the page) and Existing searches the four kinds,
    // leaving out the members and projects, and the item picked joins.
    @Test
    fun linkNewAndExistingJoinTheProject() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen")
        val other = project("Garden")
        val sizes = make(Item(title = "Sizes", roles = Role.NOTE))
        val quote = make(Item(title = "Quote", roles = Role.NOTE))
        join(quote, p)
        projects(model)
        press(model, "project-row-Kitchen")
        press(model, "project-link")
        press(model, "project-new-Task")
        onNodeWithTag("project-new-title").performTextInput("Book fitter")
        press(model, "project-new-ok")
        val made = store.itemsWithRole(Role.TASK).single()
        assertEquals(listOf(p), store.projectsOf(made))
        onNodeWithTag("task-window").assertIsDisplayed()
        press(model, "task-window-close")
        // The page still shows the project, with the new task.
        onNodeWithTag("project-title").assertTextEquals("Kitchen")
        onNodeWithTag("member-Book fitter").assertExists()

        press(model, "project-link")
        press(model, "project-link-existing")
        onNodeWithTag("link-search-panel").assertIsDisplayed()
        onNodeWithTag("hit-Sizes").assertExists()
        onNodeWithTag("hit-Quote").assertDoesNotExist()
        press(model, "link-tab-Tasks")
        onNodeWithTag("hit-Book fitter").assertDoesNotExist()
        press(model, "link-tab-Notes")
        press(model, "hit-Sizes")
        assertEquals(listOf(p), store.projectsOf(sizes))
        assertTrue(store.linksOf(p).none { it.other == other })
        onNodeWithTag("member-Sizes").assertExists()

        // A new contact is named from the typed name.
        press(model, "project-link")
        press(model, "project-new-Contact")
        onNodeWithTag("project-new-title").performTextInput("Ann Smith")
        press(model, "project-new-ok")
        val ann = store.item(store.itemsWithRole(Role.CONTACT).single())!!
        assertEquals("Ann" to "Smith", ann.firstName to ann.lastName)
        assertEquals(listOf(p), store.projectsOf(ann.id))
    }

    // Link, New Event opens it over the page, in the project; Link, New Note goes to Notes with it selected.
    @Test
    fun linkNewEventAndNoteJoinTheProject() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen")
        projects(model)
        press(model, "project-link")
        press(model, "project-new-Event")
        onNodeWithTag("project-new-title").performTextInput("Fitter visit")
        press(model, "project-new-ok")
        val visit = store.itemsWithRole(Role.EVENT).single()
        assertEquals(listOf(p), store.projectsOf(visit))
        assertEquals(P_TODAY, store.item(visit)!!.startDate)
        onNodeWithTag("event-window").assertIsDisplayed()
        press(model, "event-window-cancel")
        assertEquals(Section.Projects, model.section)
        onNodeWithTag("member-Fitter visit").assertExists()

        press(model, "project-link")
        press(model, "project-new-Note")
        onNodeWithTag("project-new-title").performTextInput("Tile sizes")
        press(model, "project-new-ok")
        val note = store.itemsWithRole(Role.NOTE).single()
        assertEquals(listOf(p), store.projectsOf(note))
        assertEquals(Section.Notes, model.section)
        assertEquals(note, model.selected?.id)
    }

    // Edits made while a sync holds the store wait for it, then run: Link, New joins; a removal leaves.
    @Test
    fun editsWhileASyncRunsAreQueued() = runSkikoComposeUiTest(size = P_NARROW) {
        openStore()
        val dir = File(store.dir)
        val peers = SyncFile(JvmFiles(), dir.path, store.clock) { store.copyId }
        assertTrue(peers.open())
        val sync = HubSync(store, peers) { P_TODAY }
        val model = AppModel(store, Any(), sync, today = { P_TODAY }, nowMs = { clock.now }, zone = { P_ZONE }).also { models += it }
        val p = project("Kitchen")
        val sizes = make(Item(title = "Sizes", roles = Role.NOTE))
        join(sizes, p)
        projects(model)
        val session = sync.session(RecordId.random(SecureRandomSource))
        val begin = HubSync::class.java.getMethod("begin\$crosspda_hub_shared", HubSession::class.java)
        val end = HubSync::class.java.getMethod("end\$crosspda_hub_shared", HubSession::class.java)
        assertEquals(true, begin.invoke(sync, session))
        press(model, "project-link")
        press(model, "project-new-Task")
        onNodeWithTag("project-new-title").performTextInput("Book fitter")
        press(model, "project-new-ok")
        model.removeFromProject(sizes, p)
        settle(model)
        assertTrue(store.itemsWithRole(Role.TASK).isEmpty()) // queued
        assertEquals(listOf(p), store.projectsOf(sizes))
        end.invoke(sync, session)
        model.reload() // as SessionDone does
        settle(model)
        assertEquals(listOf(p), store.projectsOf(store.itemsWithRole(Role.TASK).single()))
        assertTrue(store.projectsOf(sizes).isEmpty())
    }

    // With a PIN, a private project leaves the list and the "+ Project" choices, and a private member leaves the page.
    @Test
    fun privateProjectsAndMembersHideWithAPin() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen")
        val secret = make(Item(title = "Surprise", roles = Role.PROJECT, isPrivate = true))
        val shown = make(Item(title = "Sizes", roles = Role.NOTE))
        val hidden = make(Item(title = "Budget", roles = Role.NOTE, isPrivate = true))
        join(shown, p)
        join(hidden, p)
        join(shown, secret)
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        projects(model)
        onNodeWithTag("project-row-Kitchen").assertExists()
        onNodeWithTag("project-row-Surprise").assertDoesNotExist()
        onNodeWithTag("member-Sizes").assertExists()
        onNodeWithTag("member-Budget").assertDoesNotExist()
        onNodeWithTag("project-section-Notes").assertTextEquals("Notes (1)")
        assertEquals(listOf(p), model.allProjects.map { it.id })
        model.openItem(shown)
        settle(model)
        assertEquals(listOf(p), model.selectedProjects)
    }

    // The store's eventOccurrences(only = ...): a series in the set brings its changed occurrence, which replaces its date.
    @Test
    fun onlyKeepsASeriesChangedOccurrences() {
        openStore()
        val weekly = event("Site meeting", 20270104, rule = "FREQ=WEEKLY")
        val other = event("Dentist", 20270105)
        val moved = store.occurrenceTemplate(weekly, 20270111)!!.apply { startDate = 20270112 }
        assertTrue(store.changeOccurrence(weekly, 20270111, moved))
        val all = store.eventOccurrences(20270101, 20270131, only = setOf(weekly))
        assertEquals(listOf(20270104, 20270112, 20270118, 20270125), all.map { it.date })
        assertEquals(weekly, all[1].series)
        assertEquals(moved.id, all[1].item)
        assertTrue(all.none { it.item == other })
        assertEquals(listOf(moved.id), store.eventOccurrences(20270101, 20270131, only = setOf(moved.id)).map { it.item })
    }

    // --- The Project dialog (6.3) ---

    // D18: Dates and Organise, no status or priority; a target before the start stops Save at its field;
    // Escape with changes asks first; Save writes both dates in one go.
    @Test
    fun theProjectDialogChecksTheDatesAndAsksBeforeLosingChanges() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen", target = 20270301, start = 20270110)
        projects(model)
        press(model, "project-edit")
        onNodeWithTag("project-window").assertIsDisplayed()
        onNodeWithTag("project-start").assertExists()
        onNodeWithTag("project-target").assertExists()
        onNodeWithTag("priority").assertDoesNotExist()
        onNodeWithTag("notebook-field").assertDoesNotExist()
        // Unsaved changes: Escape asks; Discard leaves the project as it was.
        onNodeWithTag("project-window-title").performTextInput(" and utility")
        onNodeWithTag("project-window-title").performKeyInput { pressKey(Key.Escape) }
        settle(model)
        onNodeWithTag("project-window-ask-save").assertIsDisplayed()
        press(model, "project-window-ask-discard")
        onNodeWithTag("project-window").assertDoesNotExist()
        assertEquals("Kitchen", store.item(p)!!.title)
        // Both dates moved past the old target: one write, so it never passes through a target before the start.
        press(model, "project-edit")
        onNodeWithTag("project-start").performTextReplacement("2027-04-01")
        onNodeWithTag("project-target").performTextReplacement("2027-03-15")
        press(model, "project-window-ok")
        onNodeWithTag("project-problem").assertTextEquals("The target date is before the start date")
        onNodeWithTag("project-window").assertIsDisplayed()
        assertEquals(20270110, store.item(p)!!.projectStart)
        onNodeWithTag("project-target").performTextReplacement("2027-06-30")
        onNodeWithTag("project-window-title").performTextReplacement("Kitchen and utility")
        press(model, "project-window-ok")
        onNodeWithTag("project-window").assertDoesNotExist()
        val saved = store.item(p)!!
        assertEquals(20270401 to 20270630, saved.projectStart to saved.projectTarget)
        assertEquals("Kitchen and utility", saved.title)
        onNodeWithTag("project-dates").assertTextContains("Target: 30 Jun 2027", substring = true)
        // No date clears one; a blank name stops Save.
        press(model, "project-edit")
        press(model, "project-start-none")
        onNodeWithTag("project-window-title").performTextReplacement("")
        press(model, "project-window-ok")
        onNodeWithTag("project-problem").assertTextEquals("A project needs a name")
        onNodeWithTag("project-window-title").performTextReplacement("Kitchen")
        press(model, "project-window-ok")
        assertNull(store.item(p)!!.projectStart)
        // Move to Trash asks as Delete does; No keeps it.
        press(model, "project-edit")
        // Move to Trash asks with the dialog still open under the question; No keeps the typing (review M3), Yes trashes and closes.
        onNodeWithTag("project-window-title").performTextReplacement("Kitchen redo")
        press(model, "project-window-delete")
        onNodeWithTag("project-delete").assertExists()
        onNodeWithTag("project-window").assertExists()
        press(model, "project-delete-no")
        assertNull(store.item(p)!!.trashedAt)
        onNodeWithTag("project-window-title").assertTextEquals("Kitchen redo")
        press(model, "project-window-delete")
        onNodeWithTag("project-delete").assertExists()
        press(model, "project-delete-yes")
        assertNotNull(store.item(p)!!.trashedAt, model.editError)
        onNodeWithTag("project-window").assertDoesNotExist()
    }

    // --- Projects on items (6.4) ---

    // In a dialog the Projects row is part of the draft: Cancel keeps the memberships, Save writes them and makes a new project.
    @Test
    fun aDialogsProjectsRowSavesWithTheDraft() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val kitchen = project("Kitchen")
        val garden = project("Garden")
        val tiles = task("Order tiles")
        join(tiles, kitchen)
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        press(model, "section-Tasks")
        model.openWindow(tiles, WindowKind.Task)
        settle(model)
        onNodeWithTag("project-chip-$kitchen").assertExists()
        press(model, "project-chip-remove-$kitchen")
        press(model, "project-add")
        press(model, "project-pick-$garden")
        onNodeWithTag("project-chip-$garden").assertExists()
        press(model, "task-window-cancel")
        assertEquals(listOf(kitchen), store.projectsOf(tiles))

        model.openWindow(tiles, WindowKind.Task)
        settle(model)
        press(model, "project-chip-remove-$kitchen")
        press(model, "project-add")
        press(model, "project-pick-$garden")
        press(model, "project-add")
        press(model, "project-new")
        onNodeWithTag("project-new-name").performTextInput("Loft")
        press(model, "project-new-name-ok")
        onNodeWithTag("project-chip-new-Loft").assertExists()
        // Nothing is made before Save.
        assertEquals(2, store.itemsWithRole(Role.PROJECT).size)
        press(model, "task-window-ok")
        val loft = store.itemsWithRole(Role.PROJECT).single { store.item(it)!!.title == "Loft" }
        assertEquals(setOf(garden, loft), store.projectsOf(tiles).toSet())
    }

    // The Notes strip's project chips save at once: + Project joins, New project... makes one, the mark removes, a click opens it.
    @Test
    fun theNotesStripsProjectChipsSaveAtOnce() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val kitchen = project("Kitchen")
        val note = make(Item(title = "Sizes", roles = Role.NOTE))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        model.openItem(note)
        settle(model)
        press(model, "project-add")
        press(model, "project-pick-$kitchen")
        assertEquals(listOf(kitchen), store.projectsOf(note))
        press(model, "project-add")
        press(model, "project-new")
        onNodeWithTag("project-new-name").performTextInput("Loft")
        press(model, "project-new-name-ok")
        assertEquals(2, store.projectsOf(note).size)
        // At the narrowest width the strip may fold its last chips under "+N more".
        if (onAllNodesWithTag("strip-more").fetchSemanticsNodes().isNotEmpty()) press(model, "strip-more")
        val loft = store.projectsOf(note).single { it != kitchen }
        press(model, "project-chip-remove-$loft")
        assertEquals(listOf(kitchen), store.projectsOf(note))
        press(model, "project-chip-$kitchen")
        assertEquals(Section.Projects, model.section)
        onNodeWithTag("project-title").assertTextEquals("Kitchen")
    }

    // --- The 6.3-6.4 review fixes ---

    // M1: a projects change on a repeating event belongs to every date, so "Only <day>" is greyed.
    @Test
    fun aProjectsChangeOnARepeatingEventIsForEveryDate() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val kitchen = project("Kitchen")
        val weekly = event("Site meeting", 20270104, rule = "FREQ=WEEKLY")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        model.openEventWindow(weekly, 20270111)
        settle(model)
        // The Organise group is below the fold of the event's tab.
        onNodeWithTag("project-add").performScrollTo()
        press(model, "project-add")
        press(model, "project-pick-$kitchen")
        press(model, "event-window-ok")
        onNodeWithTag("scope-only").assertIsNotEnabled()
        onNodeWithTag("scope-why").assertTextContains("projects", substring = true)
        press(model, "scope-all")
        assertEquals(listOf(kitchen), store.projectsOf(weekly))
    }

    // M2: a start changed on another copy that would put the typed target before it refuses Save before anything is written.
    @Test
    fun theDatesAreCheckedAgainstTheStoreBeforeWriting() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen", target = 20270301, start = 20270110)
        projects(model)
        press(model, "project-edit")
        onNodeWithTag("project-target").performTextReplacement("2027-02-01")
        onNodeWithTag("project-window-title").performTextReplacement("Kitchen and hall")
        assertTrue(store.saveItem(store.item(p)!!.apply { projectStart = 20270215 }))
        press(model, "project-window-ok")
        onNodeWithTag("project-window").assertIsDisplayed()
        assertTrue(model.windowSaveProblem!!.contains("before the start"), model.windowSaveProblem)
        val kept = store.item(p)!!
        assertEquals(Triple("Kitchen", 20270215, 20270301), Triple(kept.title, kept.projectStart, kept.projectTarget))
        onNodeWithTag("project-window-title").assertTextEquals("Kitchen and hall")
    }

    // L1: a stored target before the start (another copy's) is fixed and the project renamed in one Save.
    @Test
    fun aBadStoredDateIsFixedWithARename() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen", target = 20270301, start = 20270110)
        projects(model)
        press(model, "project-edit")
        onNodeWithTag("project-target").performTextReplacement("2027-06-01")
        onNodeWithTag("project-window-title").performTextReplacement("Kitchen and hall")
        press(model, "project-window-ok")
        onNodeWithTag("project-window").assertDoesNotExist()
        assertEquals("Kitchen and hall" to 20270601, store.item(p)!!.let { it.title to it.projectTarget })
    }

    // New drafts: a task and a contact join an existing project and a new one; a project trashed before Save stops it, writing nothing.
    @Test
    fun newTaskAndContactDraftsJoinTheirProjects() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val kitchen = project("Kitchen")
        val garden = project("Garden")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        press(model, "section-Tasks")
        press(model, "tool-new")
        onNodeWithTag("task-title").performTextReplacement("Order tiles")
        press(model, "project-add")
        press(model, "project-pick-$kitchen")
        press(model, "project-add")
        press(model, "project-new")
        onNodeWithTag("project-new-name").performTextInput("Loft")
        press(model, "project-new-name-ok")
        press(model, "task-window-ok")
        val tiles = store.itemsWithRole(Role.TASK).single()
        val loft = store.itemsWithRole(Role.PROJECT).single { store.item(it)!!.title == "Loft" }
        assertEquals(setOf(kitchen, loft), store.projectsOf(tiles).toSet())

        press(model, "tool-new")
        onNodeWithTag("task-title").performTextReplacement("Dig beds")
        press(model, "project-add")
        press(model, "project-pick-$garden")
        assertTrue(store.trashItem(garden))
        press(model, "task-window-ok")
        onNodeWithTag("task-window").assertIsDisplayed()
        assertEquals(1, store.itemsWithRole(Role.TASK).size)
        press(model, "task-window-cancel")

        // Typing an existing project's name joins it rather than making a second "Kitchen".
        press(model, "section-Contacts")
        press(model, "tool-new")
        onNodeWithTag("contact-FirstName").performTextReplacement("Ann")
        press(model, "project-add")
        press(model, "project-new")
        onNodeWithTag("project-new-name").performTextInput("kitchen")
        onNodeWithTag("project-new-exists").assertExists()
        press(model, "project-new-name-ok")
        onNodeWithTag("project-chip-$kitchen").assertExists()
        press(model, "contact-window-ok")
        val ann = store.itemsWithRole(Role.CONTACT).single()
        assertEquals(listOf(kitchen), store.projectsOf(ann))
        assertEquals(1, store.itemsWithRole(Role.PROJECT).count { store.item(it)!!.title.equals("Kitchen", ignoreCase = true) })
    }

    // The contact dialog's Projects row saves with it; a chip clicked with changes typed asks first.
    @Test
    fun theContactRowSavesAndAChipAsksBeforeLeaving() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val kitchen = project("Kitchen", target = 20270301)
        val ann = make(Item(title = "Ann", firstName = "Ann", roles = Role.CONTACT))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        press(model, "section-Contacts")
        model.openWindow(ann, WindowKind.Contact)
        settle(model)
        press(model, "project-add")
        onNodeWithTag("project-pick-$kitchen").assertTextContains("Target: 1 Mar 2027", substring = true)
        press(model, "project-pick-$kitchen")
        press(model, "contact-window-ok")
        assertEquals(listOf(kitchen), store.projectsOf(ann))

        model.openWindow(ann, WindowKind.Contact)
        settle(model)
        onNodeWithTag("contact-FirstName").performTextReplacement("Anne")
        press(model, "project-chip-$kitchen")
        onNodeWithTag("open-ask-save").assertIsDisplayed()
        press(model, "open-ask-discard")
        assertEquals(Section.Projects, model.section)
        assertEquals("Ann", store.item(ann)!!.firstName)
    }

    // A private project's chip hides with a PIN and comes back with the lock once private items show.
    @Test
    fun aPrivateProjectsChipHidesAndComesBack() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val secret = make(Item(title = "Surprise", roles = Role.PROJECT, isPrivate = true))
        val tiles = task("Order tiles")
        join(tiles, secret)
        assertTrue(store.setPin(ByteArray(32) { 7 }))
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        press(model, "section-Tasks")
        model.openWindow(tiles, WindowKind.Task)
        settle(model)
        onNodeWithTag("project-chip-$secret").assertDoesNotExist()
        press(model, "task-window-cancel")
        assertTrue(store.setPin(null))
        model.reload()
        settle(model)
        model.openWindow(tiles, WindowKind.Task)
        settle(model)
        onNodeWithTag("project-chip-$secret").assertExists()
        assertTrue(model.allProjects.single { it.id == secret }.locked)
    }

    // --- 6.7 accessibility ---

    // Every control on the list, the page and the dialog has a role and a name; rows say their detail and "private";
    // Tab goes from the Look up through the list to Link, Edit... and the rows; no button label is cut at 960 x 600.
    @Test
    fun theProjectScreensAreNamedAndReachedByKeyboard() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val p = project("Kitchen", target = 20270301)
        join(task("Order tiles", due = 20270120), p)
        join(make(Item(title = "Budget", roles = Role.NOTE, isPrivate = true)), p)
        projects(model)
        for (part in listOf("project-list", "project-page")) {
            val check = controlProblems(part)
            assertTrue(check.visited >= 1 && check.problems.isEmpty(), "$part (${check.visited}): " + check.problems.joinToString())
        }
        onNodeWithTag("member-Order tiles").assertContentDescriptionContains("priority 3, 20 Jan", substring = true)
        onNodeWithTag("member-Budget").assertContentDescriptionContains("private", substring = true)
        assertEquals(emptyList(), cutButtonLabels(), "the project page")
        onNodeWithTag("project-lookup").performClick()
        tabTo("project-list")
        tabTo("project-link", limit = 6)
        tab()
        assertEquals("project-edit", focusedTag())
        tabTo("member-Order tiles", limit = 3)
        tab()
        assertEquals("member-check-Order tiles", focusedTag())

        press(model, "project-edit")
        val check = controlProblems("project-window")
        assertTrue(check.visited >= 6 && check.problems.isEmpty(), "project-window: " + check.problems.joinToString())
        assertEquals(emptyList(), cutButtonLabels(), "the Project dialog")
        press(model, "project-window-cancel")
    }

    // --- 6.8 the Tasks screen's Project filter ---

    // D17: All projects, No project and each project; a project lists its tasks with their subtasks by the device's rule,
    // from every notebook; No project leaves out every task in a project; a project trashed goes back to All projects.
    @Test
    fun theTasksProjectFilterUsesTheDevicesRule() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val kitchen = project("Kitchen")
        val garden = project("Garden")
        val tiles = task("Order tiles")
        val grout = task("Buy grout")
        assertTrue(store.addSubtask(tiles, grout))
        val sealer = task("Buy sealer")
        assertTrue(store.addSubtask(grout, sealer))
        join(tiles, kitchen)
        val dig = task("Dig beds")
        join(dig, garden)
        val other = task("Pay bills")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        press(model, "section-Tasks")
        onNodeWithTag("task-project").assertTextContains("All projects", substring = true)
        assertEquals(5, model.taskLines.size)
        press(model, "task-project")
        press(model, "task-project-$kitchen")
        assertEquals(listOf(tiles, grout, sealer), model.taskLines.map { it.id })
        assertEquals(listOf(0, 1, 2), model.taskLines.map { it.depth })
        press(model, "task-project")
        press(model, "task-project-none")
        assertEquals(listOf(other), model.taskLines.map { it.id })
        press(model, "task-project")
        press(model, "task-project-$garden")
        assertEquals(listOf(dig), model.taskLines.map { it.id })
        assertTrue(store.trashItem(garden))
        model.reload()
        settle(model)
        assertEquals(ProjectFilter.All, model.taskView.project)
        assertEquals(5, model.taskLines.size)
        assertDropDown("task-project", "All projects")
    }

    // D17 gaps: a member subtask under a parent that isn't a member; a member three levels up is past the depth limit;
    // a project ignores the notebook chosen while No project keeps it; Category and Look up narrow a project's tasks.
    @Test
    fun theProjectFilterWithTheOtherFilters() {
        openStore()
        val kitchen = project("Kitchen")
        val plan = task("Plan the house")
        val tiles = task("Order tiles")
        assertTrue(store.addSubtask(plan, tiles))
        join(tiles, kitchen)
        val top = task("Renovate")
        val a = task("Level a")
        val b = task("Level b")
        val c = task("Level c")
        assertTrue(store.addSubtask(top, a))
        assertTrue(store.addSubtask(a, b))
        assertTrue(store.addSubtask(b, c))
        join(top, kitchen)
        assertTrue(store.tagItem(top, "Shop"))
        val one = TaskView(project = ProjectFilter.One(kitchen))
        fun titles(v: TaskView, root: RecordId? = null) = filteredTaskLines(store, v, P_TODAY, root).map { it.title }
        // The member subtask is listed, its parent isn't; Level c (three below the member) is past the limit.
        assertEquals(setOf("Order tiles", "Renovate", "Level a", "Level b"), titles(one).toSet())
        assertTrue("Plan the house" !in titles(one))
        assertTrue("Level c" !in titles(one))
        // A chosen notebook: a project lists from every notebook; No project keeps to it.
        val nb = store.createNotebook("Elsewhere")!!
        assertEquals(titles(one), titles(one, nb))
        assertEquals(taskLines(store, TaskView(), P_TODAY, nb).map { it.title }.filter { it == "Plan the house" || it == "Level c" },
            titles(TaskView(project = ProjectFilter.None), nb).filter { it == "Plan the house" || it == "Level c" })
        // Category and Look up still apply.
        // Subtasks follow their task's category.
        assertEquals(setOf("Renovate", "Level a", "Level b"), titles(one.copy(category = CategoryFilter.Named("Shop"))).toSet())
        val looked = titles(one.copy(query = "level a"))
        assertTrue("Level a" in looked && "Order tiles" !in looked, "$looked")
    }

    // D17: New task while a project is chosen joins it, as on the device.
    @Test
    fun aNewTaskJoinsTheChosenProject() = runSkikoComposeUiTest(size = P_NARROW) {
        val model = model()
        val kitchen = project("Kitchen")
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        press(model, "section-Tasks")
        model.showTasks(model.taskView.copy(project = ProjectFilter.One(kitchen)))
        settle(model)
        model.createItem(Role.TASK)
        settle(model)
        onNodeWithTag("project-chip-$kitchen").assertExists()
        onNodeWithTag("task-title").performTextReplacement("Order grout")
        press(model, "task-window-ok")
        val made = store.itemsWithRole(Role.TASK).single()
        assertEquals(listOf(kitchen), store.projectsOf(made))
    }
}
