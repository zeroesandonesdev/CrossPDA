package org.crosspda.hub.store

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

/** test/pim_fixtures/logs: what a reader sees in each log, as test/pim_store/FixtureTest.cpp dumps it. */
class FixtureLogsTest {
    // Every log fixture, so one added on the C++ side is checked here too.
    private val names = fixture("logs").listFiles()!!.filter { it.name.endsWith(".log") }.map { it.name.removeSuffix(".log") }.sorted()
        .also { require(it.size >= 5) { "expected the shared log fixtures in $FIXTURES" } }
    private val loadTime = 1_799_323_200_000L // 2027-01-07 00:00 UTC

    private fun num(n: Long) = JsonPrimitive(n)
    private fun str(s: String) = JsonPrimitive(s)

    private fun dumpItem(item: Item): JsonObject {
        val j = LinkedHashMap<String, JsonElement>()
        j["id"] = str(item.id.toString())
        j["title"] = str(item.title)
        j["roles"] = JsonArray(listOf("note", "task", "event", "contact").filterIndexed { b, _ -> item.roles and (1 shl b) != 0 }.map { str(it) })
        j["notebook"] = str(item.notebook.toString())
        j["created"] = num(item.created)
        j["changed"] = num(item.changed)
        if (item.body.isNotEmpty()) j["body"] = str(item.body)
        item.trashedAt?.let { j["trashedAt"] = num(it) }
        if (item.has(Role.TASK)) {
            j["priority"] = num(item.priority.toLong())
            j["done"] = JsonPrimitive(item.done)
            item.dueDate?.let { j["dueDate"] = num(it.toLong()) }
            item.lastHandled?.let { j["lastHandled"] = num(it.toLong()) }
            item.completedAt?.let { j["completedAt"] = num(it) }
        }
        if (item.has(Role.EVENT)) {
            j["startDate"] = num(item.startDate.toLong())
            j["allDay"] = JsonPrimitive(item.allDay)
            item.startTime?.let { j["startTime"] = num(it.toLong()) }
            item.endDate?.let { j["endDate"] = num(it.toLong()) }
            item.endTime?.let { j["endTime"] = num(it.toLong()) }
            if (item.location.isNotEmpty()) j["location"] = str(item.location)
        }
        if (item.has(Role.CONTACT)) {
            j["firstName"] = str(item.firstName)
            j["lastName"] = str(item.lastName)
            j["phones"] = JsonArray(item.phones.map { JsonObject(mapOf("label" to num(it.label.toLong()), "text" to str(it.text))) })
        }
        if (item.repeatRule.isNotEmpty()) j["repeatRule"] = str(item.repeatRule)
        if (item.excludedDates.isNotEmpty()) j["excludedDates"] = JsonArray(item.excludedDates.map { num(it.toLong()) })
        if (item.unknown.isNotEmpty()) {
            j["unknownFields"] = JsonArray(item.unknown.map { f ->
                JsonObject(mapOf("tag" to num(f.tag.toLong()), "bytes" to JsonArray(f.value.map { num((it.toInt() and 0xFF).toLong()) })))
            })
        }
        return JsonObject(j)
    }

    private fun dump(store: PimStore, opened: PimStore.OpenResult): JsonObject {
        val status = when (opened.log.status) {
            Log.OpenStatus.Ok -> "ok"
            Log.OpenStatus.Created -> "created"
            Log.OpenStatus.ReadOnlyNewer -> "readOnlyNewer"
            Log.OpenStatus.Failed -> "failed"
        }
        val open = JsonObject(mapOf(
            "status" to str(status), "tornTail" to JsonPrimitive(opened.log.tornTail),
            "damagedRegions" to num(opened.log.damagedRegions.toLong()), "writable" to JsonPrimitive(store.writable),
        ))
        val notebooks = ArrayList<JsonElement>()
        fun walk(parent: RecordId) {
            for (id in store.childNotebooks(parent)) {
                val n = store.notebook(id)!!
                notebooks += JsonObject(mapOf("id" to str(id.toString()), "name" to str(n.name), "parent" to str(n.parent.toString())))
                walk(id)
            }
        }
        walk(RecordId.ZERO)
        val ids = ArrayList<RecordId>()
        store.forEachItem { ids += it.id }
        ids += store.trash()
        ids.sort()
        val items = ArrayList<JsonElement>()
        val links = ArrayList<JsonObject>()
        val tagIds = LinkedHashSet<RecordId>()
        val linkTypes = mapOf(LinkType.Attached to "attached", LinkType.SubtaskOf to "subtaskOf", LinkType.OccurrenceOf to "occurrenceOf", LinkType.HasTag to "hasTag")
        for (id in ids) {
            items += dumpItem(store.getItem(id)!!)
            for (l in store.linksOf(id)) {
                if (!l.outgoing) continue
                val m = linkedMapOf<String, JsonElement>("id" to str(l.link.toString()), "type" to str(linkTypes[l.type]!!),
                    "from" to str(id.toString()), "to" to str(l.other.toString()))
                if (l.originalDate != 0) m["originalDate"] = num(l.originalDate.toLong())
                links += JsonObject(m)
            }
            tagIds += store.tagsOf(id)
        }
        val tags = tagIds.sorted().map { JsonObject(mapOf("id" to str(it.toString()), "name" to str(store.tag(it)!!.name))) }
        return JsonObject(mapOf(
            "open" to open, "notebooks" to JsonArray(notebooks), "items" to JsonArray(items),
            "links" to JsonArray(links.sortedBy { it["id"]!!.str }), "tags" to JsonArray(tags),
        ))
    }

    @Test
    fun everyLogReadsAsTheCppStoreReadsIt() {
        for (name in names) {
            val t = TestStore.withLog(fixture("logs/$name.log").readBytes(), loadTime)
            val opened = t.open()
            val expected = JsonObject(fixtureJson("logs/$name.json").filterKeys { it != "about" })
            assertEquals(expected, dump(t.store, opened), "logs/$name")
        }
    }

    /** Where the firmware stamped a save, the Kotlin writer's rule gives the same tag 65520. */
    @Test
    fun firmwareStampsFollowTheWritersRule() {
        var checked = 0
        for (name in names) {
            val data = fixture("logs/$name.log").readBytes()
            val held = HashMap<RecordId, Entry>()
            scanEntries(data) { h, at ->
                val e = EntryCodec.decode(data, at, at + h.size)!!
                // The firmware writes stamps on every save of an item or settings record: any tag 65520 must be valid.
                if ((e.type == TYPE_ITEM || e.type == TYPE_SETTINGS) && !e.isDeleted && e.field(TAG_FIELD_STAMPS) != null) {
                    assertTrue(FieldStamps.of(e).wasValid, "logs/$name ${e.id} at $at: firmware stamps read as invalid")
                    val fields = e.fields.filter { it.tag != TAG_FIELD_STAMPS }
                    val want = FieldStamps.forSave(held[e.id], fields, e.version, e.origin, e.type).encode(e.origin, e.type)
                    assertEquals(want, e.fields.single { it.tag == TAG_FIELD_STAMPS }, "logs/$name ${e.id} at $at")
                    checked++
                }
                if (e.isRecord && held[e.id]?.let { e.winsOver(it) } != false) held[e.id] = e
            }
        }
        println("firmware-stamped saves checked: $checked")
        assertTrue(checked >= 7, "only $checked firmware-stamped saves found (logs/stamps.log has 7)")
    }

    @Test
    fun everyEntryRoundTripsByteForByte() {
        for (name in names) {
            val data = fixture("logs/$name.log").readBytes()
            var count = 0
            scanEntries(data) { h, at ->
                val bytes = data.copyOfRange(at, at + h.size)
                val e = assertNotNull(EntryCodec.decode(bytes))
                assertTrue(bytes.contentEquals(e.encode()), "logs/$name entry at $at")
                // Typed records too: decoding then encoding gives the same fields.
                val typed = when (e.type) {
                    TYPE_ITEM -> if (e.isDeleted) null else encodeItemFields(decodeItem(e).first)
                    TYPE_NOTEBOOK -> if (e.isDeleted) null else encodeNotebook(decodeNotebook(e).first).fields
                    TYPE_TAG -> if (e.isDeleted) null else encodeTag(decodeTag(e).first).fields
                    TYPE_LINK -> if (e.isDeleted) null else encodeLink(decodeLink(e).first).fields
                    else -> null
                }
                if (typed != null) {
                    val stored = e.fields.filter { it.tag != TAG_FIELD_STAMPS }
                    assertEquals(stored, typed, "logs/$name typed record at $at")
                }
                count++
            }
            assertTrue(count > 1, "logs/$name has entries")
        }
    }
}
