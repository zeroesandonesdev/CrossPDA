package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

/**
 * Note and notebook order and repeating tasks, mirroring
 * test/pim_store/PimStoreTest.cpp (Notes.*), OrganiseTest.cpp (Notebooks.*)
 * and RepeatStoreTest.cpp (RepeatingTasks.*).
 */
class OrderAndRepeatTest {
    private fun newStore(): TestStore = TestStore().also {
        it.open()
        assertTrue(it.store.ensureDefaultNotebook("Inbox"))
    }

    private fun reopen(t: TestStore) = PimStore(t.files, t.clock, CountingRandom(77), "/CrossPDA").also { it.open() }

    private fun note(s: PimStore, title: String) = Item(title = title, roles = Role.NOTE).also { assertTrue(s.createItem(it)) }.id

    @Test
    fun movingANoteUp() {
        val t = newStore()
        val s = t.store
        val a = note(s, "A")
        val b = note(s, "B")
        val c = note(s, "C")
        assertTrue(s.moveNoteBefore(c, a))
        assertEquals(listOf(c, a, b), s.notesInNotebook(s.defaultNotebook()))
        assertEquals(listOf(c, a, b), reopen(t).let { it.notesInNotebook(it.defaultNotebook()) })
        // Last when "before" is zero; refused for itself, an unknown note and a trashed one.
        assertTrue(s.moveNoteBefore(c, RecordId.ZERO))
        assertEquals(listOf(a, b, c), s.notesInNotebook(s.defaultNotebook()))
        assertFalse(s.moveNoteBefore(a, a))
        assertFalse(s.moveNoteBefore(a, RecordId.random(CountingRandom(5))))
        assertTrue(s.trashItem(b))
        assertFalse(s.moveNoteBefore(b, RecordId.ZERO))
    }

    @Test
    fun repeatedMovesRespaceTheNotebook() {
        val s = newStore().store
        val a = note(s, "A")
        val b = note(s, "B")
        // Each move halves the space below the other, so the notebook is spaced out again along the way.
        for (i in 0 until 40) assertTrue(s.moveNoteBefore(if (i % 2 == 1) a else b, if (i % 2 == 1) b else a))
        val order = s.notesInNotebook(s.defaultNotebook())
        assertEquals(listOf(a, b), order)
        assertTrue(s.item(a)!!.notePosition > 0)
    }

    @Test
    fun notebookCyclesAreRejected() {
        val s = newStore().store
        val tech = s.createNotebook("Technology")!!
        val computers = s.createNotebook("Computers", tech)!!
        val server = s.createNotebook("Server", computers)!!
        assertFalse(s.moveNotebook(tech, computers, RecordId.ZERO))
        assertFalse(s.moveNotebook(tech, server, RecordId.ZERO))
        assertFalse(s.moveNotebook(tech, tech, RecordId.ZERO))
        assertEquals(listOf(tech, computers, server), s.notebookPath(server))
    }

    @Test
    fun notebookSiblingsKeepTheirOrder() {
        val t = newStore()
        val s = t.store
        val a = s.createNotebook("A")!!
        val b = s.createNotebook("B")!!
        val c = s.createNotebook("C")!!
        assertTrue(s.moveNotebook(c, RecordId.ZERO, a))
        val inbox = s.defaultNotebook()
        assertEquals(listOf(inbox, c, a, b), s.childNotebooks(RecordId.ZERO))
        for (i in 0 until 30) assertTrue(s.moveNotebook(if (i % 2 == 1) a else b, RecordId.ZERO, if (i % 2 == 1) b else a))
        assertEquals(listOf(inbox, c, a, b), reopen(t).childNotebooks(RecordId.ZERO))
        // Moving under another notebook changes its parent.
        assertTrue(s.moveNotebook(b, c, RecordId.ZERO))
        assertEquals(listOf(c, b), s.notebookPath(b))
    }

    private fun bins(s: PimStore, due: Int, lastHandled: Int? = null): RecordId =
        Item(title = "Bins", roles = Role.TASK, dueDate = due, repeatRule = "FREQ=WEEKLY;BYDAY=TU", lastHandled = lastHandled)
            .also { assertTrue(s.createItem(it)) }.id

    @Test
    fun nextDueDateAfterCompletion() {
        val t = newStore()
        val id = bins(t.store, 20270105)
        assertEquals(PimStore.TaskDue(0, 20270105), t.store.taskDue(id, 20270104))
        assertTrue(t.store.handleTaskOccurrence(id, 20270104, true))
        val again = reopen(t)
        assertEquals(PimStore.TaskDue(0, 20270112), again.taskDue(id, 20270104))
        val item = again.item(id)!!
        assertEquals(20270105, item.lastHandled)
        assertFalse(item.done) // a repeating task never becomes done
    }

    @Test
    fun threeWeeksAway() {
        val s = newStore().store
        val id = bins(s, 20261201, 20261229)
        assertEquals(PimStore.TaskDue(20270119, 20270126), s.taskDue(id, 20270121))
    }

    @Test
    fun skipping() {
        val s = newStore().store
        val id = bins(s, 20261201, 20261229)
        assertTrue(s.handleTaskOccurrence(id, 20270121, false))
        assertEquals(PimStore.TaskDue(0, 20270126), s.taskDue(id, 20270121))
        assertNull(s.item(id)!!.completedAt)
    }

    @Test
    fun dueOnTodayIsNextNotMissed() {
        val s = newStore().store
        val id = bins(s, 20270105)
        assertEquals(PimStore.TaskDue(20270105, 20270112), s.taskDue(id, 20270112))
    }
}
