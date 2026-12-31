package org.crosspda.hub.sync

import kotlinx.serialization.json.JsonObject
import org.crosspda.hub.store.DEV
import org.crosspda.hub.store.Entry
import org.crosspda.hub.store.EntryCodec
import org.crosspda.hub.store.FLAG_DELETED
import org.crosspda.hub.store.Field
import org.crosspda.hub.store.FieldStamps
import org.crosspda.hub.store.FileInfo
import org.crosspda.hub.store.HUB
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.ItemTag
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.TAG_FIELD_STAMPS
import org.crosspda.hub.store.TAG_SWEPT_FOR
import org.crosspda.hub.store.TYPE_ITEM
import org.crosspda.hub.store.TestStore
import org.crosspda.hub.store.arr
import org.crosspda.hub.store.entryOf
import org.crosspda.hub.store.fileFields
import org.crosspda.hub.store.fixtureJson
import org.crosspda.hub.store.hexToBytes
import org.crosspda.hub.store.logWith
import org.crosspda.hub.store.num
import org.crosspda.hub.store.withStamps
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The hub's file sweep (pim-projects D6) after the group 5 review: labels, late links, the counting link. */
class FileSweepTest {
    private val log = "/CrossPDA/records-1.log"
    private val file = RecordId(hexToBytes("c79085b40d129e5913457b1c7a2d2a4b")!!)
    private val note = RecordId(hexToBytes("7a9fb325228417c4d7203666f9ec93ea")!!)

    private fun hubOf(doc: JsonObject): TestStore =
        TestStore.withLog(logWith(HUB, doc["hub"]!!.arr.map { entryOf(it) }), doc["hubWallClock"]!!.num).also { it.open() }

    private fun batches(doc: JsonObject) = doc["batches"]!!.arr.map { it.arr.map { e -> entryOf(e) } }

    private fun written(t: TestStore, from: Int): List<Entry> {
        val bytes = t.files.files[log]!!
        return EntryCodec.decodeAll(bytes.copyOfRange(from, bytes.size))!!
    }

    private fun label(e: Entry) = e.field(TAG_SWEPT_FOR)?.let { RecordId(it) }

    private fun runCase(name: String, compactFirst: Boolean = false): Pair<TestStore, List<Entry>> {
        val doc = fixtureJson("projects/merge/$name.json")
        val t = hubOf(doc)
        val start = t.files.files[log]!!.size
        val m = HubMerge(t.store) { 20261224 }
        for (b in batches(doc)) assertTrue(m.receiveBatch(b))
        var out = written(t, start)
        if (compactFirst) {
            assertTrue(t.store.log.compact())
            val after = t.files.files.keys.single { it.startsWith("/CrossPDA/records-") && it != log }
            val size = t.files.files[after]!!.size
            assertTrue(m.endOfDirection())
            val bytes = t.files.files[after]!!
            out = out + EntryCodec.decodeAll(bytes.copyOfRange(size, bytes.size))!!
        } else {
            assertTrue(m.endOfDirection())
            out = written(t, start)
        }
        return t to out
    }

    @Test
    fun aFileWhoseLinkWasDeletedWhileTheNoteLivesIsSweptForItself() {
        for (compact in listOf(false, true)) {
            val (t, out) = runCase("file-link-deleted-note-lives", compact)
            val marker = out.last()
            assertEquals(file, marker.id)
            assertTrue(marker.isDeleted)
            assertEquals(file, label(marker), "not the live note (compacted first: $compact)")
            assertNull(t.store.item(file))
            assertNotNull(t.store.item(note))
        }
    }

    @Test
    fun aLateLinkBringsANeverLinkedFileBack() {
        val (t, out) = runCase("file-never-linked")
        assertEquals(file, label(out.last()))
        assertNull(t.store.item(file))
        // The link was only late (a relay cut between the file and its link).
        val link = fixtureJson("projects/merge/file-after-note-deleted.json")["batches"]!!.arr[0].arr.map { entryOf(it) }.last()
        val m = HubMerge(t.store) { 20261224 }
        assertTrue(m.receiveBatch(listOf(link)))
        assertEquals(1, m.restored)
        assertNotNull(t.store.item(file))
        assertEquals(note, t.store.noteOf(file))
        val size = t.files.files[log]!!.size
        assertTrue(m.endOfDirection())
        assertTrue(HubMerge(t.store) { 20261224 }.receiveBatch(listOf(link)))
        assertEquals(size, t.files.files[log]!!.size, "nothing more to write")
    }

    @Test
    fun deletingTheNoteOfANonCountingLinkKeepsTheFile() {
        val t = TestStore().also { it.open() }
        val s = t.store
        assertTrue(s.ensureDefaultNotebook("Inbox"))
        val a = Item(title = "A", roles = Role.NOTE).also { assertTrue(s.createItem(it)) }.id
        val b = Item(title = "B", roles = Role.NOTE).also { assertTrue(s.createItem(it)) }.id
        val f = Item(title = "Quote", roles = Role.FILE, unknown = fileFields(FileInfo("Quote.pdf", 3, ByteArray(32) { 1 }, "", "PC")).toMutableList())
        assertTrue(s.createAttachedFile(f, a))
        // A second "attachment of" link, as another copy could make before syncing.
        val second = org.crosspda.hub.store.Link(RecordId.random(org.crosspda.hub.store.CountingRandom(99)), f.id, b, org.crosspda.hub.store.LinkType.AttachmentOf.code)
        assertTrue(s.writeRecord(org.crosspda.hub.store.TYPE_LINK, second.id, org.crosspda.hub.store.encodeLink(second).fields) != null)
        val counting = s.noteOf(f.id)
        val other = if (counting == a) b else a
        // The device deletes the note the non-counting link names.
        val marker = Entry(TYPE_ITEM, FLAG_DELETED, other, DEV, s.log.find(other)!!.entry.version + (1L shl 20))
        val m = HubMerge(s) { 20261224 }
        assertTrue(m.receiveBatch(listOf(marker)))
        assertTrue(m.endOfDirection())
        assertNotNull(s.item(f.id), "the file follows its counting note only")
        assertEquals(counting, s.noteOf(f.id))
    }

    @Test
    fun aHeldRetiredFieldIsDroppedInOneNewVersion() {
        val t = TestStore().also { it.open() }
        val s = t.store
        val p = Item(title = "Bathroom", roles = Role.PROJECT).also { assertTrue(s.createItem(it)) }.id
        val h = s.log.find(p)!!.entry
        val v = h.version + (1L shl 20)
        // From an earlier device build: a status (1280) and a rename, both stamped.
        val fields = (h.fields.filter { it.tag != TAG_FIELD_STAMPS && it.tag != ItemTag.TITLE } +
            Field(ItemTag.TITLE, "Bathroom renovation".encodeToByteArray()) + Field(1280, byteArrayOf(3))).sortedBy { it.tag }
        val old = FieldStamps.of(h)
        val e = Entry(TYPE_ITEM, 0, p, DEV, v, withStamps(fields, FieldStamps(v, old.base, mapOf(ItemTag.TITLE to v, 1280 to v), old.body, true), DEV, TYPE_ITEM))
        val start = t.files.files[log]!!.size
        assertTrue(HubMerge(s) { 20261224 }.receiveBatch(listOf(e)))
        val out = written(t, start)
        assertEquals(1, out.size)
        assertEquals(s.copyId, out[0].origin)
        assertTrue(out[0].fields.none { it.tag == 1280 })
        assertTrue(1280 !in FieldStamps.of(out[0]).listed)
        assertEquals("Bathroom renovation", s.item(p)!!.title)
        val size = t.files.files[log]!!.size
        assertTrue(HubMerge(s) { 20261224 }.receiveBatch(listOf(e)))
        assertEquals(size, t.files.files[log]!!.size, "replaying writes nothing")
    }
}
