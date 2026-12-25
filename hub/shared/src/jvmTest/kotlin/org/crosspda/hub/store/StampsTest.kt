package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

/** Field stamps (docs/pim-record-format.md, "Field stamps"). */
class StampsTest {
    private val id = RecordId(ByteArray(16) { 7 })
    private fun text(tag: Int, s: String) = Field(tag, s.encodeToByteArray())
    private val v1 = 100L shl 16
    private val v2 = 200L shl 16
    private val v3 = 300L shl 16

    private fun entry(origin: CopyId, version: Long, fields: List<Field>, stamps: FieldStamps?) =
        Entry(TYPE_ITEM, 0, id, origin, version, if (stamps == null) fields else withStamps(fields, stamps, origin, TYPE_ITEM))

    @Test
    fun aNewRecordIsStampedAtItsVersion() {
        val s = FieldStamps.forSave(null, listOf(text(1, "a")), v1, DEV, TYPE_ITEM)
        val f = s.encode(DEV, TYPE_ITEM)
        assertEquals(TAG_FIELD_STAMPS, f.tag)
        assertEquals(16, f.value.size)
        assertEquals(v1, f.value.u64(0))
        assertEquals(v1, f.value.u64(8))
    }

    @Test
    fun aChangedFieldIsListedAndOthersKeepTheBase() {
        val old = entry(DEV, v1, listOf(text(1, "a"), text(774, "x")), FieldStamps.fresh(v1, DEV))
        val s = FieldStamps.forSave(old, listOf(text(1, "b"), text(774, "x")), v2, DEV, TYPE_ITEM)
        assertEquals(v1, s.base)
        assertEquals(mapOf(1 to v2), s.listed)
        assertEquals(BodyStamp(v1, DEV), s.body)
        assertEquals(16 + 10, s.encode(DEV, TYPE_ITEM).value.size)
    }

    @Test
    fun aRemovedFieldStaysListedWithNoField() {
        val old = entry(DEV, v1, listOf(text(1, "a"), text(774, "x")), FieldStamps.fresh(v1, DEV))
        val s = FieldStamps.forSave(old, listOf(text(1, "a")), v2, DEV, TYPE_ITEM)
        assertEquals(mapOf(774 to v2), s.listed)
        val later = entry(DEV, v2, listOf(text(1, "a")), s)
        val s3 = FieldStamps.forSave(later, listOf(text(1, "c")), v3, DEV, TYPE_ITEM)
        assertEquals(mapOf(1 to v3, 774 to v2), s3.listed)
    }

    @Test
    fun bodyEditsRecordOriginAndBasedOn() {
        val fromHub = entry(HUB, v1, listOf(text(2, "hub text")), FieldStamps.fresh(v1, HUB))
        val s = FieldStamps.forSave(fromHub, listOf(text(2, "my text")), v2, DEV, TYPE_ITEM)
        assertEquals(BodyStamp(v2, DEV, v1, HUB), s.body)
        val f = s.encode(DEV, TYPE_ITEM)
        assertEquals(16 + 34, f.value.size) // the body entry
        val mine = entry(DEV, v2, listOf(text(2, "my text")), s)
        // A consecutive edit on one copy keeps the based-on.
        val s3 = FieldStamps.forSave(mine, listOf(text(2, "more")), v3, DEV, TYPE_ITEM)
        assertEquals(BodyStamp(v3, DEV, v1, HUB), s3.body)
        // The body entry is written whenever the implied one would be wrong: another copy saves an unchanged body.
        val other = FieldStamps.forSave(mine, listOf(text(2, "my text"), text(1, "t")), v3, HUB, TYPE_ITEM)
        val parsed = FieldStamps.of(entry(HUB, v3, listOf(text(1, "t"), text(2, "my text")), other))
        assertEquals(BodyStamp(v2, DEV, v1, HUB), parsed.body)
    }

    @Test
    fun invalidStampsCountAsAbsent() {
        val good = withStamps(listOf(text(1, "a")), FieldStamps.fresh(v1, DEV), DEV, TYPE_ITEM)
        // stamped-for differs from the entry's version (edited by firmware that predates stamps)
        val stale = FieldStamps.of(Entry(TYPE_ITEM, 0, id, DEV, v2, good))
        assertFalse(stale.wasValid)
        assertEquals(v2, stale.base)
        assertEquals(BodyStamp(v2, DEV), stale.body)
        // tags out of order
        val w = ByteWriter().apply { u64(v1); u64(v1); u16(5); u64(v1); u16(3); u64(v1) }
        val bad = Entry(TYPE_ITEM, 0, id, DEV, v1, listOf(Field(TAG_FIELD_STAMPS, w.toByteArray())))
        assertFalse(FieldStamps.of(bad).wasValid)
        // wrong length
        val short = Entry(TYPE_ITEM, 0, id, DEV, v1, listOf(Field(TAG_FIELD_STAMPS, ByteArray(20))))
        assertFalse(FieldStamps.of(short).wasValid)
        assertTrue(FieldStamps.of(Entry(TYPE_ITEM, 0, id, DEV, v1, good)).wasValid)
    }

    /** In settings records tag 2 is a plain field: a 10-byte stamp entry, no body rule (format, "Field stamps"). */
    @Test
    fun settingsTagTwoIsAPlainField() {
        val doc = fixtureJson("sync/merge/settings-fields.json")
        val (d10, h30) = doc["hub"]!!.arr.map { entryOf(it) }
        val d40 = entryOf(doc["batches"]!!.arr.single().arr.single())
        val s = FieldStamps.of(d40)
        assertTrue(s.wasValid)
        assertEquals(mapOf(2 to d40.version), s.listed)
        assertEquals(d40.version, s.stampOf(2, TYPE_SETTINGS))
        assertFalse(s.bodyListed)
        // The device's label edit and the hub's default-notebook change, each saved by this store, byte for byte.
        for ((origin, before, after) in listOf(Triple(DEV, d10, d40), Triple(HUB, d10, h30))) {
            val t = TestStore.withLog(logWith(origin, listOf(before)), VersionClock.timeOf(after.version))
            t.open()
            val written = assertNotNull(t.store.writeRecord(TYPE_SETTINGS, after.id, after.fields.filter { it.tag != TAG_FIELD_STAMPS }))
            assertContentEquals(after.encode(), written.encode(), "settings save by $origin")
        }
        // A label saved through the API: 16 + 10 bytes, readable by the firmware's rule.
        val t = TestStore.withLog(logWith(HUB, listOf(d10)), VersionClock.timeOf(d40.version))
        t.open()
        assertTrue(t.store.setCustomLabel(0, "Alarm code"))
        val e = t.store.log.find(RecordId.settings(1))!!.entry
        val f = e.fields.single { it.tag == TAG_FIELD_STAMPS }
        assertEquals(16 + 10, f.value.size)
        assertEquals(mapOf(2 to e.version), FieldStamps.of(e).listed)
    }

    /** Every fixture entry's stamps read as the generator's summary says (base, listed tags, body entry, stale). */
    @Test
    fun stampsReadAsEveryFixtureSummarySays() {
        val t0 = 1_798_113_600_000L // make_sync_fixtures.py T0
        fun secs(v: Long) = (VersionClock.timeOf(v) - t0).floorDiv(1000)
        fun signed(n: Long) = if (n >= 0) "+$n" else "$n"
        val files = fixture("sync").walkTopDown().filter { it.isFile && it.name.endsWith(".json") && it.name != "pairing.json" }.toList()
        assertTrue(files.size >= 30)
        var checked = 0
        val stampsRe = Regex("""stamps\([^)]*\)""")
        fun visit(j: kotlinx.serialization.json.JsonElement) {
            when (j) {
                is kotlinx.serialization.json.JsonObject -> {
                    val hex = j["hex"]
                    val summary = j["summary"]
                    if (hex != null && summary != null) {
                        val e = entryOf(j)
                        val want = stampsRe.find(summary.str)?.value
                        val raw = e.fields.firstOrNull { it.tag == TAG_FIELD_STAMPS }
                        val s = FieldStamps.of(e)
                        val got = when {
                            raw == null -> null
                            !s.wasValid -> want?.takeIf { it.contains("STALE") } ?: "invalid"
                            else -> {
                                val fs = s.listed.toSortedMap().entries.joinToString(",") { "${it.key}@${signed(secs(it.value))}" }
                                "stamps(base ${signed(secs(s.base))}s${if (fs.isNotEmpty()) ";$fs" else ""}${if (s.bodyListed) "; body" else ""})"
                            }
                        }
                        if (!e.isDeleted) {
                            assertEquals(want, got, summary.str)
                            checked++
                        }
                    } else {
                        j.values.forEach { visit(it) }
                    }
                }
                is kotlinx.serialization.json.JsonArray -> j.forEach { visit(it) }
                else -> {}
            }
        }
        for (f in files) visit(kotlinx.serialization.json.Json.parseToJsonElement(f.readText()))
        println("fixture entries with summaries checked: $checked")
        assertTrue(checked >= 100)
    }

    @Test
    fun aSaveMatchesTheGeneratorsEditByteForByte() {
        // sync/export: 'First' at D+10s, then the title edited to 'Second' at D+30s, stamps(base +10s; 1@+30).
        val store = fixtureJson("sync/export/records-above-vector.json")["store"]!!.arr.map { entryOf(it) }
        val first = store.first { it.field(1)?.decodeToString() == "First" }
        val second = store.first { it.field(1)?.decodeToString() == "Second" }
        val t = TestStore.withLog(logWith(DEV, listOf(first)), VersionClock.timeOf(second.version))
        t.open()
        val written = assertNotNull(t.store.writeRecord(TYPE_ITEM, second.id, second.fields.filter { it.tag != TAG_FIELD_STAMPS }))
        assertContentEquals(second.encode(), written.encode())
    }
}
