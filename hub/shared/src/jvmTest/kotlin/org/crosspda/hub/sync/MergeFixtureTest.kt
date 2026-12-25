package org.crosspda.hub.sync

import org.crosspda.hub.store.EntryCodec
import org.crosspda.hub.store.HUB
import org.crosspda.hub.store.TestStore
import org.crosspda.hub.store.arr
import org.crosspda.hub.store.entryOf
import org.crosspda.hub.store.fixture
import org.crosspda.hub.store.fixtureJson
import org.crosspda.hub.store.logWith
import org.crosspda.hub.store.num
import org.crosspda.hub.store.obj
import org.crosspda.hub.store.str
import org.crosspda.hub.store.toHex
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

class MergeFixtureTest {
    private val log = "/CrossPDA/records-1.log"

    private fun run(name: String, batches: List<List<org.crosspda.hub.store.Entry>>? = null): Triple<List<String>, HubMerge, TestStore> {
        val doc = fixtureJson("sync/merge/$name.json")
        val t = TestStore.withLog(logWith(HUB, doc["hub"]!!.arr.map { entryOf(it) }), doc["hubWallClock"]!!.num)
        t.open()
        val start = t.files.files[log]!!.size
        val m = HubMerge(t.store) { doc["localDate"]!!.num.toInt() }
        for (b in batches ?: doc["batches"]!!.arr.map { it.arr.map { e -> entryOf(e) } }) if (!m.receiveBatch(b)) break
        val bytes = t.files.files[log]!!
        val written = EntryCodec.decodeAll(bytes.copyOfRange(start, bytes.size))!!.map { it.encode().toHex() }
        return Triple(written, m, t)
    }

    @Test
    fun everyMergeFixture() {
        val names = fixture("sync/merge").listFiles()!!.filter { it.name.endsWith(".json") }.map { it.name.removeSuffix(".json") }.sorted()
        assertTrue(names.size >= 30)
        val failures = ArrayList<String>()
        for (name in names) {
            val expect = fixtureJson("sync/merge/$name.json")["expect"]!!.obj
            val (written, m, _) = run(name)
            if (expect["abort"] != null) {
                if (m.abort != expect["abort"]!!.num.toInt() || written.isNotEmpty()) failures += "$name: abort ${m.abort}, wrote ${written.size}"
                continue
            }
            val want = expect["written"]!!.arr.map { it.obj["hex"]!!.str }
            if (written != want) failures += "$name: wrote\n  ${written.joinToString("\n  ")}\nwant\n  ${want.joinToString("\n  ")}"
            if (m.conflicts != expect["conflicts"]!!.num.toInt()) failures += "$name: conflicts ${m.conflicts}"
            if (m.restored != expect["restored"]!!.num.toInt()) failures += "$name: restored ${m.restored}"
        }
        assertEquals(emptyList(), failures, failures.joinToString("\n"))
    }

    /** Every fixture's batches merged a second time change nothing (design D6: idempotent). */
    @Test
    fun mergingTheSameBatchesAgainChangesNothing() {
        val names = fixture("sync/merge").listFiles()!!.filter { it.name.endsWith(".json") }.map { it.name.removeSuffix(".json") }
        for (name in names) {
            val doc = fixtureJson("sync/merge/$name.json")
            if (doc["expect"]!!.obj["abort"] != null) continue
            val batches = doc["batches"]!!.arr.map { it.arr.map { e -> entryOf(e) } }
            val (_, m, t) = run(name)
            val before = t.files.files[log]!!.size
            val again = HubMerge(t.store) { doc["localDate"]!!.num.toInt() }
            for (b in batches) assertTrue(again.receiveBatch(b), name)
            assertEquals(before, t.files.files[log]!!.size, "$name wrote again")
            assertEquals(0, again.conflicts + again.restored, name)
            assertTrue(m.abort == null)
        }
    }
}
