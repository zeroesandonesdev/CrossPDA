package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Projects and attachments in the hub's store (pim-projects task 5.1, design D3, D4, D6, D18). */
class ProjectStoreTest {
    private val t = TestStore().also {
        it.open()
        it.store.ensureDefaultNotebook("Inbox")
    }
    private val s = t.store

    private fun make(item: Item): RecordId {
        assertTrue(s.createItem(item), "${s.lastError}")
        return item.id
    }

    private fun project(title: String = "Bathroom renovation") = make(Item(title = title, roles = Role.PROJECT))
    private fun note(title: String = "Tile sizes") = make(Item(title = title, roles = Role.NOTE))
    private fun task(title: String = "Order tiles") = make(Item(title = title, roles = Role.TASK))

    private val quote = FileInfo("Quote - tiler.pdf", 1_234_567, ByteArray(32) { it.toByte() }, "application/pdf", "OFFICE-PC")
    private fun file(info: FileInfo = quote) = make(Item(title = "Quote - tiler", roles = Role.FILE, unknown = fileFields(info).toMutableList()))

    private fun stored(id: RecordId) = s.log.find(id)!!.entry

    @Test
    fun projectsAndFilesAreInNoNotebook() {
        val p = project()
        val f = file()
        val n = note()
        for (id in listOf(p, f)) {
            assertTrue(stored(id).field(ItemTag.NOTEBOOK)!!.all { it.toInt() == 0 }, "tag 6 written as zeros")
            assertEquals(RecordId.ZERO, s.notebookOf(s.item(id)!!))
        }
        assertEquals(s.defaultNotebook(), s.notebookOf(s.item(n)!!))
        assertEquals(listOf(n), s.itemsInNotebook(s.defaultNotebook(), onlyThis = true))
        // A notebook value written by older firmware is ignored, and the next save writes zeros again.
        val old = s.item(p)!!.copy(notebook = s.defaultNotebook())
        assertTrue(s.writeRecord(TYPE_ITEM, p, encodeItemFields(old)) != null)
        assertEquals(RecordId.ZERO, s.notebookOf(s.item(p)!!))
        assertEquals(listOf(n), s.itemsInNotebook(s.defaultNotebook(), onlyThis = true))
        assertTrue(s.saveItem(s.item(p)!!.also { it.title = "Renamed" }))
        assertTrue(stored(p).field(ItemTag.NOTEBOOK)!!.all { it.toInt() == 0 })
        // Projects and files don't stop a notebook from being deleted.
        val other = s.createNotebook("Other")!!
        val moved = s.item(f)!!.copy(notebook = other)
        assertTrue(s.writeRecord(TYPE_ITEM, f, encodeItemFields(moved)) != null)
        assertTrue(s.deleteNotebook(other))
    }

    @Test
    fun projectDates() {
        val p = s.item(project())!!
        p.projectStart = 20270112
        p.projectTarget = 20270105
        assertFalse(s.saveItem(p.deepCopy()))
        assertEquals(ItemError.TargetBeforeStart, s.lastError)
        assertNull(s.item(p.id)!!.projectTarget)
        p.projectTarget = 20270129
        assertTrue(s.saveItem(p.deepCopy()))
        assertEquals(20270112, s.item(p.id)!!.projectStart)
        assertEquals(20270129, s.item(p.id)!!.projectTarget)
        p.projectTarget = 20270230
        assertFalse(s.saveItem(p.deepCopy()))
        assertEquals(ItemError.BadDate, s.lastError)
        // Removing the role takes its fields.
        val plain = s.item(p.id)!!
        removeRole(plain, Role.PROJECT)
        assertNull(plain.projectStart)
    }

    @Test
    fun aNewProjectWritesNoStatusOrPriority() {
        val p = project("Garden shed")
        val tags = stored(p).fields.map { it.tag }
        assertTrue(tags.none { it in 1280..1535 }, "$tags")
    }

    @Test
    fun retiredProjectTagsAreDroppedWithTheirStamps() {
        val p = project()
        // Test data from an earlier device build: status done, priority high, finished at, each with a stamp.
        val e = stored(p)
        val extra = listOf(Field(1280, byteArrayOf(3)), Field(1281, byteArrayOf(1)), Field(1284, uintBytes(1_797_940_800_000, 8)))
        val fields = (e.fields.filter { it.tag != TAG_FIELD_STAMPS } + extra).sortedBy { it.tag }
        val version = s.clock.next()
        val stamps = FieldStamps(version, FieldStamps.of(e).base, mapOf(1280 to version, 1281 to version, 1284 to version), FieldStamps.of(e).body, true)
        assertTrue(s.log.appendExact(Entry(TYPE_ITEM, 0, p, s.copyId, version, withStamps(fields, stamps, s.copyId, TYPE_ITEM))) != null)
        s.refresh(p)
        val item = s.item(p)!!
        assertTrue(item.unknown.none { it.tag in ItemTag.RETIRED })
        assertTrue(s.saveItem(item.also { it.title = "Bathroom" }))
        val after = stored(p)
        assertTrue(after.fields.none { it.tag in ItemTag.RETIRED })
        assertTrue(FieldStamps.of(after).listed.keys.none { it in ItemTag.RETIRED }, "${FieldStamps.of(after).listed}")
    }

    @Test
    fun membershipRules() {
        val p = project()
        val other = project("Kitchen")
        val n = note()
        val tk = task()
        val f = file()
        assertTrue(s.addToProject(tk, p))
        assertTrue(s.addToProject(tk, p), "already a member")
        assertEquals(1, s.log.slots.values.count { it.entry.type == TYPE_LINK && !it.entry.isDeleted })
        assertTrue(s.addToProject(tk, other))
        assertTrue(s.addToProject(n, p))
        assertFalse(s.addToProject(other, p), "no sub-projects")
        assertFalse(s.addToProject(f, p), "a file reaches a project only through its note")
        assertFalse(s.addToProject(n, tk), "to must be a project")
        assertEquals(listOf(n, tk).sorted(), s.membersOf(p))
        assertEquals(listOf(p, other).sorted(), s.projectsOf(tk))
        // Trashing the project keeps its links; restoring it brings the members back.
        assertTrue(s.trashItem(p))
        assertFalse(s.addToProject(n, p))
        assertEquals(listOf(other), s.projectsOf(tk))
        assertTrue(s.restoreItem(p))
        assertEquals(listOf(n, tk).sorted(), s.membersOf(p))
        // Deleting the project keeps its members.
        assertTrue(s.deleteItem(p))
        assertNotNull(s.item(tk))
        assertNotNull(s.item(n))
        assertEquals(listOf(other), s.projectsOf(tk))
        assertFalse(s.removeFromProject(n, p))
    }

    @Test
    fun attachmentRules() {
        val n = note()
        val n2 = note("Other note")
        val tk = task()
        val f = file()
        assertFalse(s.attachFile(f, tk), "only to a note")
        assertFalse(s.attachFile(n2, n), "only a file")
        assertTrue(s.attachFile(f, n))
        assertTrue(s.attachFile(f, n), "already there")
        assertFalse(s.attachFile(f, n2), "a file has one note")
        assertEquals(listOf(f), s.attachmentsOf(n))
        assertEquals(n, s.noteOf(f))
        assertEquals(quote, fileInfo(s.item(f)!!))
    }

    @Test
    fun aFileAndItsLinkAreMadeInOneAppend() {
        val n = note()
        val tk = task()
        val before = t.files.files["/CrossPDA/records-1.log"]!!.size
        val f = Item(title = "Quote - tiler", roles = Role.FILE, unknown = fileFields(quote).toMutableList())
        assertFalse(s.createAttachedFile(f.deepCopy(), tk), "only on a note")
        assertFalse(s.createAttachedFile(Item(title = "No fields", roles = Role.FILE), n), "a file needs its fields")
        assertEquals(before, t.files.files["/CrossPDA/records-1.log"]!!.size)
        assertTrue(s.createAttachedFile(f, n))
        assertEquals(listOf(f.id), s.attachmentsOf(n))
        assertEquals(RecordId.ZERO, s.notebookOf(s.item(f.id)!!))
        val bytes = t.files.files["/CrossPDA/records-1.log"]!!
        assertEquals(listOf(TYPE_ITEM, TYPE_LINK), EntryCodec.decodeAll(bytes.copyOfRange(before, bytes.size))!!.map { it.type })
    }

    @Test
    fun aFilesFieldsNeverChange() {
        val f = s.item(file())!!
        assertTrue(s.saveItem(f.deepCopy().also { it.title = "Tiler's quote" }), "the title may change")
        val renamed = f.deepCopy().also { it.unknown = fileFields(quote.copy(name = "Other.pdf")).toMutableList() }
        assertFalse(s.saveItem(renamed))
        assertEquals(ItemError.FileChanged, s.lastError)
        val noRole = f.deepCopy().also { it.roles = Role.NOTE }
        assertFalse(s.saveItem(noRole))
        assertEquals(ItemError.FileChanged, s.lastError)
        val made = s.item(note())!!.also { it.roles = Role.NOTE or Role.FILE }
        assertFalse(s.saveItem(made), "the file role can't be added")
        assertEquals("Quote - tiler.pdf", fileInfo(s.item(f.id)!!)!!.name)
    }

    @Test
    fun trashingANoteKeepsItsFilesAndDeletingItTakesThem() {
        val n = note()
        val f = file()
        assertTrue(s.attachFile(f, n))
        assertTrue(s.trashItem(n))
        assertNotNull(s.item(f))
        assertTrue(s.restoreItem(n))
        assertEquals(listOf(f), s.attachmentsOf(n))
        assertTrue(s.deleteItem(n))
        assertNull(s.item(f))
        assertEquals(n, RecordId(stored(f).field(TAG_DELETED_WITH)!!))
        // Bringing back what deleting the note took brings its file and the file's link back (hub-sync D8).
        assertEquals(2, s.bringBack(n))
        assertNotNull(s.item(f))
        assertEquals(n, s.noteOf(f))
    }

    @Test
    fun inboxAdoptionLeavesProjectsAndFiles() {
        val from = s.defaultNotebook()
        val to = s.createNotebook("Device Inbox")!!
        val n = note()
        val p = project()
        val f = file()
        // As older firmware may write them: the default notebook in tag 6.
        for (id in listOf(p, f)) assertTrue(s.writeRecord(TYPE_ITEM, id, encodeItemFields(s.item(id)!!.copy(notebook = from))) != null)
        val before = listOf(p, f).associateWith { stored(it).version }
        assertTrue(s.adoptNotebook(from, to))
        assertEquals(to, s.item(n)!!.notebook)
        for ((id, v) in before) assertEquals(v, stored(id).version, "not moved")
    }
}
