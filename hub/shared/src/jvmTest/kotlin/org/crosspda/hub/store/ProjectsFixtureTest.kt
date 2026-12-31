package org.crosspda.hub.store

import kotlinx.serialization.json.JsonNull
import org.crosspda.hub.sync.HubMerge
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/** test/pim_fixtures/projects (pim-projects task 2.1), as test/pim_store/ProjectsTest.cpp reads it. */
class ProjectsFixtureTest {
    private val log = "/CrossPDA/records-1.log"

    private fun id(hex: String) = RecordId(hexToBytes(hex)!!)

    private fun openStore(): Pair<TestStore, List<Entry>> {
        val doc = fixtureJson("projects/store.json")
        val entries = doc["store"]!!.arr.map { entryOf(it) }
        val t = TestStore.withLog(logWith(HUB, entries), 1_798_804_800_000)
        t.open()
        return t to entries
    }

    @Test
    fun theStoreReadsAsTheFixtureSays() {
        val (t, _) = openStore()
        val s = t.store
        val expect = fixtureJson("projects/store.json")["expect"]!!.obj
        for (want in expect["items"]!!.arr.map { it.obj }) {
            val item = s.item(id(want["id"]!!.str))!!
            val name = want["name"]!!.str
            assertEquals(want["title"]!!.str, item.title, name)
            assertEquals(want["roles"]!!.num.toInt(), item.roles, name)
            val nb = want["notebook"]!!
            assertEquals(if (nb is JsonNull) RecordId.ZERO else id(nb.str), s.notebookOf(item), name)
            assertEquals(nb is JsonNull, !inNotebook(item.roles), name)
            want["project"]?.obj?.let { p ->
                assertEquals(p["startDate"]?.num?.toInt(), item.projectStart, name)
                assertEquals(p["targetDate"]?.num?.toInt(), item.projectTarget, name)
                // Status, priority and finished at are retired (D18): the stored record may hold them, the item never does.
                val retired = p["retiredFields"]?.arr?.map { it.num.toInt() }.orEmpty()
                assertEquals(retired, s.log.find(item.id)!!.entry.fields.map { it.tag }.filter { it in ItemTag.RETIRED }, name)
            }
            assertTrue(item.unknown.none { it.tag in ItemTag.RETIRED }, name)
            want["file"]?.obj?.let { f ->
                val info = fileInfo(item)!!
                assertEquals(f["name"]!!.str, info.name, name)
                assertEquals(f["size"]!!.num, info.size, name)
                assertEquals(f["sha256"]!!.str, info.sha256.toHex(), name)
                assertEquals(f["mediaType"]!!.str, info.mediaType, name)
                assertEquals(f["addedOn"]!!.str, info.addedOn, name)
            }
            val unknown = item.unknown.map { it.tag }.filter { !(item.has(Role.FILE) && it in 1536..1540) }
            assertEquals(want["unknownFields"]?.arr?.map { it.num.toInt() }.orEmpty(), unknown, name)
        }
        val links = expect["links"]!!.arr.map { it.obj }
        assertEquals(links.map { it["id"]!!.str }, s.log.slots.values.map { it.entry }.filter { it.type == TYPE_LINK && !it.isDeleted }.map { it.id.bytes().toHex() }.sorted())
        for ((nb, ids) in expect["inNotebook"]!!.obj) {
            assertEquals(ids.arr.map { it.str }, s.itemsInNotebook(id(nb), 0xFF, true, PimStore.Hidden.Include).map { it.bytes().toHex() }, nb)
        }
        for ((m, ids) in expect["projectsOf"]!!.obj) assertEquals(ids.arr.map { it.str }, s.projectsOf(id(m)).map { it.bytes().toHex() }, m)
        for ((p, ids) in expect["membersOf"]!!.obj) assertEquals(ids.arr.map { it.str }, s.membersOf(id(p)).map { it.bytes().toHex() }, p)
        for ((n, ids) in expect["attachmentsOf"]!!.obj) assertEquals(ids.arr.map { it.str }, s.attachmentsOf(id(n)).map { it.bytes().toHex() }, n)
    }

    @Test
    fun savingAProjectDropsItsRetiredFields() {
        val (t, _) = openStore()
        val expect = fixtureJson("projects/store.json")["expect"]!!.obj
        for (want in expect["items"]!!.arr.map { it.obj }.filter { it["project"]?.obj?.get("retiredFields") != null }) {
            val item = t.store.item(id(want["id"]!!.str))!!
            assertTrue(t.store.saveItem(item.also { it.title += " (saved)" }))
            val stored = t.store.log.find(item.id)!!.entry
            assertTrue(stored.fields.none { it.tag in ItemTag.RETIRED }, want["name"]!!.str)
            assertTrue(FieldStamps.of(stored).listed.keys.none { it in ItemTag.RETIRED }, want["name"]!!.str)
        }
    }

    @Test
    fun removingAMembershipDeletesBothLinks() {
        val (t, _) = openStore()
        for (case in fixtureJson("projects/store.json")["expect"]!!.obj["removeMembership"]!!.arr.map { it.obj }) {
            val before = t.files.files[log]!!.size
            assertTrue(t.store.removeFromProject(id(case["member"]!!.str), id(case["project"]!!.str)))
            val bytes = t.files.files[log]!!
            val written = EntryCodec.decodeAll(bytes.copyOfRange(before, bytes.size))!!
            assertTrue(written.all { it.isDeleted && it.type == TYPE_LINK })
            assertEquals(case["deletes"]!!.arr.map { it.str }, written.map { it.id.bytes().toHex() })
            assertEquals(emptyList(), t.store.projectsOf(id(case["member"]!!.str)))
        }
    }

    @Test
    fun everyEntryIsWrittenBackByteForByte() {
        val (t, entries) = openStore()
        assertTrue(t.store.log.compact())
        val winning = entries.groupBy { it.id }.mapValues { (_, es) -> es.reduce { a, b -> if (b.winsOver(a)) b else a } }
        for ((rid, e) in winning) assertEquals(e.encode().toHex(), t.store.log.find(rid)!!.bytes.toHex(), rid.toString())
    }

    @Test
    fun deletingANoteTakesItsFile() {
        val doc = fixtureJson("projects/delete/note-with-file.json")
        val copy = CopyId.parse(doc["copyId"]!!.str)!!
        val t = TestStore.withLog(logWith(copy, doc["store"]!!.arr.map { entryOf(it) }), doc["wallClock"]!!.num)
        t.open()
        val before = t.files.files[log]!!.size
        assertTrue(t.store.deleteItem(id(doc["deleteItem"]!!.str)))
        val bytes = t.files.files[log]!!
        val written = EntryCodec.decodeAll(bytes.copyOfRange(before, bytes.size))!!.map { it.encode().toHex() }
        assertEquals(doc["expectWritten"]!!.arr.map { it.obj["hex"]!!.str }, written)
    }

    private fun mergeNames() = fixture("projects/merge").listFiles()!!.filter { it.name.endsWith(".json") }.map { it.name.removeSuffix(".json") }.sorted()

    private fun merge(t: TestStore, doc: kotlinx.serialization.json.JsonObject): HubMerge {
        val m = HubMerge(t.store) { doc["localDate"]!!.num.toInt() }
        for (b in doc["batches"]!!.arr.map { it.arr.map { e -> entryOf(e) } }) assertTrue(m.receiveBatch(b))
        if (doc["endOfDirection"]?.str == "true") assertTrue(m.endOfDirection())
        return m
    }

    /**
     * Cases whose expected markers the group 5 review changed (a file swept
     * with no deleted note is labelled "swept for" itself, not plain or the
     * live note); the reference hub and these fixtures are updated after
     * device task 4.8. [FileSweepTest] checks the new labels until then.
     */
    private val pendingFixtureUpdate = setOf("file-link-deleted-note-lives", "file-never-linked")

    @Test
    fun everyProjectsMergeFixture() {
        val names = mergeNames()
        assertEquals(7, names.size)
        val failures = ArrayList<String>()
        for (name in names - pendingFixtureUpdate) {
            val doc = fixtureJson("projects/merge/$name.json")
            val t = TestStore.withLog(logWith(CopyId.parse(doc["hubCopyId"]!!.str)!!, doc["hub"]!!.arr.map { entryOf(it) }), doc["hubWallClock"]!!.num)
            t.open()
            val start = t.files.files[log]!!.size
            val m = merge(t, doc)
            val bytes = t.files.files[log]!!
            val written = EntryCodec.decodeAll(bytes.copyOfRange(start, bytes.size))!!.map { it.encode().toHex() }
            val expect = doc["expect"]!!.obj
            val want = expect["written"]!!.arr.map { it.obj["hex"]!!.str }
            if (written != want) failures += "$name: wrote\n  ${written.joinToString("\n  ")}\nwant\n  ${want.joinToString("\n  ")}"
            if (m.conflicts != expect["conflicts"]!!.num.toInt()) failures += "$name: conflicts ${m.conflicts}"
            if (m.restored != expect["restored"]!!.num.toInt()) failures += "$name: restored ${m.restored}"
            // The same batches and end of direction again write nothing.
            val again = merge(t, doc)
            if (t.files.files[log]!!.size != bytes.size || again.conflicts + again.restored != 0) failures += "$name: wrote again"
        }
        assertEquals(emptyList(), failures, failures.joinToString("\n"))
    }
}
