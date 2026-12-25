package org.crosspda.hub.sync

import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Link
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.TYPE_LINK
import org.crosspda.hub.store.encodeLink
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.TestStore
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

/** A desktop edit that a sync changed underneath keeps its text as a design D7 conflict note. */
class LocalConflictTest {
    @Test
    fun theNoteIsInConflictsAttachedAndPrivateLikeTheItem() {
        val t = TestStore().also { it.open(); assertTrue(it.store.ensureDefaultNotebook("Inbox")) }
        val s = t.store
        val item = Item(title = "Plan", body = "synced", roles = Role.NOTE, isPrivate = true)
        assertTrue(s.createItem(item))
        val id = assertNotNull(s.keepAsConflictNote(item, "typed here", 20270105))
        val note = s.item(id)!!
        assertEquals("Plan (conflict, 2027-01-05)", note.title)
        assertEquals("typed here", note.body)
        assertEquals(CONFLICTS_NOTEBOOK, note.notebook)
        assertEquals("Conflicts", s.notebook(CONFLICTS_NOTEBOOK)!!.name)
        assertTrue(note.isPrivate)
        assertEquals(0, note.sourceKind)
        assertTrue(s.linksOf(item.id).any { it.type == LinkType.Attached && it.outgoing && it.other == id })
        // A second one reuses the notebook.
        assertNotNull(s.keepAsConflictNote(item, "again", 20270105))
        assertEquals(1, s.childNotebooks(org.crosspda.hub.store.RecordId.ZERO).count { it == CONFLICTS_NOTEBOOK })
    }

    @Test
    fun theTitleMatchesTheMergeFormat() {
        assertEquals("x (conflict, 0999-02-03)", conflictTitle("x", 9990203))
    }

    @Test
    fun aRetryFindsTheNoteItAlreadyMade() {
        val t = TestStore().also { it.open(); assertTrue(it.store.ensureDefaultNotebook("Inbox")) }
        val s = t.store
        val item = Item(title = "Plan", body = "synced", roles = Role.NOTE)
        assertTrue(s.createItem(item))
        val first = assertNotNull(s.keepAsConflictNote(item, "typed", 20270105))
        // As after a save that failed once the note was written: the retry makes no second note.
        assertEquals(first, s.keepAsConflictNote(item, "typed", 20270105))
        // A note made but left unattached (a cut) gets its link on the retry.
        val loose = Item(title = conflictTitle("Other", 20270105), body = "x", roles = Role.NOTE, notebook = CONFLICTS_NOTEBOOK)
        assertTrue(s.createItem(loose))
        val other = Item(title = "Other", roles = Role.NOTE).also { assertTrue(s.createItem(it)) }
        assertEquals(loose.id, s.keepAsConflictNote(other, "x", 20270105))
        assertTrue(s.linksOf(other.id).any { it.type == LinkType.Attached && it.other == loose.id })
        assertEquals(2, s.itemsInNotebook(CONFLICTS_NOTEBOOK, Role.NOTE, onlyThis = true).size)
    }

    @Test
    fun aChangedOccurrenceOfAPrivateSeriesGivesAPrivateNote() {
        val t = TestStore().also { it.open(); assertTrue(it.store.ensureDefaultNotebook("Inbox")) }
        val s = t.store
        val series = Item(title = "Therapy", roles = Role.EVENT, allDay = true, startDate = 20270105, repeatRule = "FREQ=WEEKLY", isPrivate = true)
        assertTrue(s.createItem(series))
        val changed = Item(title = "Therapy", roles = Role.EVENT, allDay = true, startDate = 20270113)
        assertTrue(s.createItem(changed))
        val link = Link(RecordId.random(CountingRandom(9)), changed.id, series.id, LinkType.OccurrenceOf.code, originalDate = 20270112)
        assertNotNull(s.writeRecord(TYPE_LINK, link.id, encodeLink(link).fields))
        assertFalse(changed.isPrivate)
        val id = assertNotNull(s.keepAsConflictNote(s.item(changed.id)!!, "typed", 20270105))
        assertTrue(s.item(id)!!.isPrivate)
    }

    @Test
    fun aPublicNoteOrOneAttachedElsewhereIsNotReused() {
        val t = TestStore().also { it.open(); assertTrue(it.store.ensureDefaultNotebook("Inbox")) }
        val s = t.store
        val open = Item(title = "Plan", roles = Role.NOTE).also { assertTrue(s.createItem(it)) }
        val publicNote = assertNotNull(s.keepAsConflictNote(open, "typed", 20270105))
        val secret = Item(title = "Plan", roles = Role.NOTE, isPrivate = true).also { assertTrue(s.createItem(it)) }
        val privateNote = assertNotNull(s.keepAsConflictNote(secret, "typed", 20270105))
        assertNotEquals(publicNote, privateNote)
        assertTrue(s.item(privateNote)!!.isPrivate)
        // Same title and privacy, but the note is already attached to another item.
        val twin = Item(title = "Plan", roles = Role.NOTE).also { assertTrue(s.createItem(it)) }
        assertNotEquals(publicNote, s.keepAsConflictNote(twin, "typed", 20270105))
    }
}
