package org.crosspda.hub.store

import kotlinx.serialization.json.JsonObject
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/**
 * test/pim_fixtures/tasks (tasks-without-notebooks 5.1 and 5.2), as the
 * device's test/pim_store/TidyTest.cpp reads it: the notebook rule, the
 * refusal, and the tidy on each `tidy/` store.
 */
class TasksTidyFixtureTest {
    private val log = "/CrossPDA/records-1.log"

    private fun id(hex: String) = RecordId(hexToBytes(hex)!!)

    private fun tidyCases() = fixture("tasks/tidy").listFiles()!!.filter { it.name.endsWith(".json") }.map { it.name.removeSuffix(".json") }.sorted()

    private fun storeOf(doc: JsonObject, entries: List<Entry>): TestStore {
        val t = TestStore.withLog(logWith(CopyId.parse(doc["copyId"]!!.str)!!, entries), doc["wallClock"]!!.num)
        assertTrue(t.open().log.status != Log.OpenStatus.Failed)
        return t
    }

    private fun written(t: TestStore, from: Int): List<Entry> {
        val bytes = t.files.files[log]!!
        return EntryCodec.decodeAll(bytes.copyOfRange(from, bytes.size))!!
    }

    /** Every live record of [type], sorted by ID. */
    private fun live(t: TestStore, type: Int) =
        t.store.log.slots.values.map { it.entry }.filter { it.type == type && !it.isDeleted }.sortedBy { it.id }

    private fun fieldsOf(e: Entry, skip: Set<Int>) =
        e.fields.filter { it.tag != TAG_FIELD_STAMPS && it.tag !in skip }.map { listOf(it.tag.toString(), it.value.toHex()) }

    private fun assertItemsAndLinks(t: TestStore, expect: JsonObject, what: String) {
        val items = expect["items"]!!.arr.map { it.obj }
        val got = live(t, TYPE_ITEM)
        assertEquals(items.map { it["id"]!!.str }, got.map { it.id.bytes().toHex() }, "$what: the items")
        for ((want, e) in items.zip(got)) {
            val name = "$what: ${want["id"]!!.str}"
            assertEquals(want["roles"]!!.num.toInt(), t.store.item(e.id)!!.roles, name)
            assertEquals(want["fields"]!!.arr.map { f -> f.arr.let { listOf(it[0].num.toString(), it[1].str) } }, fieldsOf(e, emptySet()), name)
        }
        val links = expect["links"]!!.arr.map { it.obj }
        val gotLinks = live(t, TYPE_LINK)
        assertEquals(links.map { it["id"]!!.str }, gotLinks.map { it.id.bytes().toHex() }, "$what: the links")
        for ((want, e) in links.zip(gotLinks)) {
            val l = decodeLink(e).first
            val name = "$what: link ${want["id"]!!.str}"
            assertEquals(want["from"]!!.str, l.from.bytes().toHex(), name)
            assertEquals(want["to"]!!.str, l.to.bytes().toHex(), name)
            assertEquals(want["fields"]!!.arr.map { f -> f.arr.let { listOf(it[0].num.toString(), it[1].str) } }, fieldsOf(e, setOf(1, 2)), name)
        }
    }

    private fun inNotebookOf(t: TestStore, want: JsonObject) {
        for ((nb, ids) in want) {
            assertEquals(ids.arr.map { it.str }, t.store.itemsInNotebook(id(nb), 0xFF, true, PimStore.Hidden.Include).map { it.bytes().toHex() }, nb)
        }
    }

    // D1 and D2: every roles value in the fixture.
    @Test
    fun theNotebookRuleAndTheRefusal() {
        for (case in fixtureJson("tasks/rules.json")["cases"]!!.arr.map { it.obj }) {
            val roles = case["roles"]!!.num.toInt()
            assertEquals(case["inNotebook"]!!.str == "true", inNotebook(roles), "roles $roles in a notebook")
            val item = Item(title = "x", roles = roles)
            assertEquals(case["refused"]!!.str == "true", validateItem(item) == ItemError.TaskMixed, "roles $roles refused")
        }
    }

    // The hub's own saves refuse a task with a note or contact; a new task gets no notebook, a new note the default.
    @Test
    fun theHubsSavesFollowTheRule() {
        val t = TestStore()
        t.open()
        assertTrue(t.store.ensureDefaultNotebook("Inbox"))
        val mixed = Item(title = "Fencing ideas", roles = Role.NOTE or Role.TASK)
        assertTrue(!t.store.createItem(mixed))
        assertEquals(ItemError.TaskMixed, t.store.lastError)
        val task = Item(title = "Book car service", roles = Role.TASK)
        assertTrue(t.store.createItem(task))
        assertTrue(t.store.item(task.id)!!.notebook.isZero)
        assertEquals(RecordId.ZERO, t.store.notebookOf(t.store.item(task.id)!!))
        val timed = Item(title = "Fix fence", roles = Role.TASK or Role.EVENT, startDate = 20271212, startTime = 600, endDate = 20271212, endTime = 720)
        assertTrue(t.store.createItem(timed), "${t.store.lastError}")
        assertTrue(t.store.item(timed.id)!!.notebook.isZero)
        val note = Item(title = "Shed plan", roles = Role.NOTE)
        assertTrue(t.store.createItem(note))
        assertEquals(t.store.defaultNotebook(), t.store.item(note.id)!!.notebook)
        val contact = t.store.item(note.id)!!.also { it.roles = Role.NOTE or Role.TASK }
        assertTrue(!t.store.saveItem(contact))
        assertEquals(ItemError.TaskMixed, t.store.lastError)
        // Notebook lists leave tasks out.
        assertEquals(listOf(note.id), t.store.itemsInNotebook(t.store.defaultNotebook()))
    }

    // D4: each tidy store gives the fixture's records, writes as many entries, restamps only what it says, and a
    // second run writes nothing.
    @Test
    fun theTidyGivesTheFixturesRecords() {
        for (name in tidyCases()) {
            val doc = fixtureJson("tasks/tidy/$name.json")
            val entries = doc["store"]!!.arr.map { entryOf(it) }
            val t = storeOf(doc, entries)
            val before = doc["before"]!!.obj
            assertEquals(before["mixed"]!!.arr.map { it.str }, live(t, TYPE_ITEM).filter { taskMixed(t.store.item(it.id)!!.roles) }.map { it.id.bytes().toHex() }, "$name: mixed")
            inNotebookOf(t, before["inNotebook"]!!.obj)
            val stored = t.store.log.slots.mapValues { it.value.entry }
            val size = t.files.files[log]!!.size
            assertEquals(0, t.store.tidyTasks(), name)
            val expect = doc["expect"]!!.obj
            assertEquals(expect["writes"]!!.num.toInt(), written(t, size).size, "$name: writes")
            assertItemsAndLinks(t, expect, name)
            inNotebookOf(t, expect["inNotebook"]!!.obj)
            val restamped = HashMap<String, List<Int>>()
            for ((rid, old) in stored) {
                if (old.type != TYPE_ITEM || old.isDeleted) continue
                val now = t.store.log.find(rid)!!.entry
                if (now.version == old.version) continue
                val a = FieldStamps.of(old)
                val b = FieldStamps.of(now)
                val tags = (old.fields + now.fields).map { it.tag }.filter { it != TAG_FIELD_STAMPS }.toSortedSet()
                restamped[rid.bytes().toHex()] = tags.filter { a.stampOf(it, TYPE_ITEM) != b.stampOf(it, TYPE_ITEM) }
            }
            assertEquals(expect["restamped"]!!.obj.mapValues { (_, v) -> v.arr.map { it.num.toInt() } }, restamped, "$name: restamped")
            val again = t.files.files[log]!!.size
            assertEquals(0, t.store.tidyTasks(), name)
            assertEquals(again, t.files.files[log]!!.size, "$name: a second run writes nothing")
        }
    }

    // D4: a power cut after any of the hub's own writes, then the next open's tidy, gives the same records.
    @Test
    fun aCutTidyFinishesAtTheNextRun() {
        for (name in tidyCases()) {
            val doc = fixtureJson("tasks/tidy/$name.json")
            if (doc["cutAfterEachWrite"]?.str != "true") continue
            val entries = doc["store"]!!.arr.map { entryOf(it) }
            val full = storeOf(doc, entries)
            val size = full.files.files[log]!!.size
            full.store.tidyTasks()
            val mine = written(full, size)
            for (k in 0 until mine.size) {
                val t = storeOf(doc, entries + mine.take(k))
                assertEquals(0, t.store.tidyTasks(), "$name cut after $k")
                assertItemsAndLinks(t, doc["expect"]!!.obj, "$name cut after $k")
            }
        }
    }

    // The tag 6 clear works on the stored entry: an odd field value (here a text field with bytes that are not
    // UTF-8) comes back byte for byte, and tag 4 is kept.
    @Test
    fun theClearRewritesOnlyTag6() {
        val t = TestStore()
        t.open()
        assertTrue(t.store.ensureDefaultNotebook("Inbox"))
        val nb = t.store.defaultNotebook()
        val tid = RecordId(ByteArray(16) { 7 })
        val fields = listOf(
            Field(ItemTag.TITLE, byteArrayOf(0x46, 0xFF.toByte(), 0x78)), Field(ItemTag.CHANGED, uintBytes(1234, 8)),
            Field(ItemTag.ROLES, byteArrayOf(Role.TASK.toByte())), Field(ItemTag.NOTEBOOK, nb.bytes()),
        )
        assertTrue(t.store.writeRecord(TYPE_ITEM, tid, fields) != null)
        val old = t.store.log.find(tid)!!.entry
        assertEquals(0, t.store.tidyTasks())
        val now = t.store.log.find(tid)!!.entry
        assertEquals(fields.map { it.tag to it.value.toHex() }.map { if (it.first == ItemTag.NOTEBOOK) it.first to "00".repeat(16) else it },
            now.fields.filter { it.tag != TAG_FIELD_STAMPS }.map { it.tag to it.value.toHex() })
        val a = FieldStamps.of(old)
        val b = FieldStamps.of(now)
        assertEquals(listOf(ItemTag.NOTEBOOK), fields.map { it.tag }.filter { a.stampOf(it, TYPE_ITEM) != b.stampOf(it, TYPE_ITEM) })
    }
}
