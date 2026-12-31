package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The store API, mirroring the main cases of test/pim_store/PimStoreTest.cpp and friends. */
class StoreTest {
    private fun newStore(): TestStore = TestStore().also {
        it.open()
        assertTrue(it.store.ensureDefaultNotebook("Inbox"))
    }

    private fun reopen(t: TestStore) = PimStore(t.files, t.clock, CountingRandom(77), "/CrossPDA").also { it.open() }

    private fun note(title: String, body: String = "") = Item(title = title, body = body, roles = Role.NOTE)
    private fun task(title: String) = Item(title = title, roles = Role.TASK)

    // Redesign 16.11: Paste's several items in one durable write, all or none.
    @Test
    fun createItemsWritesAllOrNone() {
        val t = newStore()
        val s = t.store
        val items = listOf(task("Milk"), task("Bread"), note("Shopping", "- eggs"), note("Second"))
        assertTrue(s.createItems(items))
        assertTrue(items.all { !it.id.isZero })
        assertEquals(listOf("Milk", "Bread", "Shopping", "Second"), items.map { reopen(t).getItem(it.id)!!.title })
        // New notes in one notebook keep their order.
        assertTrue(items[3].notePosition > items[2].notePosition)
        // Stamped as a single create would be.
        val stamps = FieldStamps.of(s.log.find(items[0].id)!!.entry)
        assertTrue(stamps.wasValid)
        // One refused item: nothing is written and every ID is cleared.
        val before = s.log.slots.size
        val bad = listOf(task("Fine"), Item(title = "Bad", roles = Role.TASK, priority = 9))
        assertFalse(s.createItems(bad))
        assertEquals(ItemError.BadPriority, s.lastError)
        assertTrue(bad.all { it.id.isZero })
        assertEquals(before, s.log.slots.size)
    }

    @Test
    fun createItemsLeavesNothingWhenTheWriteFails() {
        val failing = FailingFiles()
        val s = PimStore(failing, FakeClock(1_798_804_800_000), CountingRandom(), "/CrossPDA")
        s.open()
        assertTrue(s.ensureDefaultNotebook("Inbox"))
        val before = s.log.slots.size
        failing.fail = true
        val items = listOf(task("Milk"), task("Bread"))
        assertFalse(s.createItems(items))
        assertTrue(items.all { it.id.isZero })
        failing.fail = false
        assertEquals(before, s.log.slots.size)
        assertTrue(s.itemsWithRole(Role.TASK).isEmpty())
        // The log is still usable, and a reopen finds neither task.
        assertTrue(s.createItems(listOf(task("Eggs"))))
        val back = PimStore(failing, FakeClock(1_798_804_800_000), CountingRandom(77), "/CrossPDA").also { it.open() }
        assertEquals(listOf("Eggs"), back.itemsWithRole(Role.TASK).map { back.getItem(it)!!.title })
    }

    @Test
    fun createSaveAndReadBack() {
        val t = newStore()
        val s = t.store
        val n = note("Fence posts", "Need 12")
        assertTrue(s.createItem(n))
        assertFalse(n.id.isZero)
        assertEquals(s.defaultNotebook(), n.notebook)
        assertEquals(PimStore.NOTE_GAP, n.notePosition)
        t.clock.now += 60_000
        val edit = s.getItem(n.id)!!.apply { body = "Need 14" }
        assertTrue(s.saveItem(edit))
        val back = reopen(t).getItem(n.id)!!
        assertEquals("Need 14", back.body)
        assertEquals(n.created, back.created)
        assertEquals(t.clock.now, back.changed)
        // The save was stamped: the body changed at the new version, by this copy.
        val e = s.log.find(n.id)!!.entry
        val stamps = FieldStamps.of(e)
        assertTrue(stamps.wasValid)
        assertEquals(e.version, stamps.body.version)
        assertEquals(e.version, stamps.stampOf(ItemTag.CHANGED, TYPE_ITEM))
        assertEquals(s.log.slots.size, reopen(t).log.slots.size)
    }

    @Test
    fun validationRefusesBadItems() {
        val s = newStore().store
        val bad = task("x").apply { priority = 9 }
        assertFalse(s.createItem(bad))
        assertEquals(ItemError.BadPriority, s.lastError)
        assertTrue(bad.id.isZero)
        val ev = Item(title = "e", roles = Role.EVENT, startDate = 20270105, startTime = 600, endTime = 500)
        assertFalse(s.createItem(ev))
        assertEquals(ItemError.EndBeforeStart, s.lastError)
        val rep = task("r").apply { repeatRule = "FREQ=WEEKLY" }
        assertFalse(s.createItem(rep))
        assertEquals(ItemError.RepeatWithoutStart, s.lastError)
    }

    @Test
    fun removingARoleRemovesItsWholeTagRange() {
        val s = newStore().store
        // A task and event (a note and task can't be saved: tasks-without-notebooks D2).
        val item = Item(title = "both", roles = Role.EVENT or Role.TASK, dueDate = 20270110, priority = 3, startDate = 20270110, allDay = true)
        item.unknown.add(Field(700, byteArrayOf(1)))
        item.unknown.add(Field(800, byteArrayOf(2)))
        assertTrue(s.createItem(item))
        val edit = s.getItem(item.id)!!
        removeRole(edit, Role.TASK)
        assertTrue(s.saveItem(edit))
        val back = s.getItem(item.id)!!
        assertEquals(Role.EVENT, back.roles)
        assertNull(back.dueDate)
        assertEquals(listOf(800), back.unknown.map { it.tag })
        val stamps = FieldStamps.of(s.log.find(item.id)!!.entry)
        val v = s.log.find(item.id)!!.entry.version
        for (tag in listOf(ItemTag.ROLES, ItemTag.DUE_DATE, ItemTag.PRIORITY, 700)) assertEquals(v, stamps.listed[tag], "tag $tag")
    }

    @Test
    fun trashHidesAndRestoreBringsBack() {
        val t = newStore()
        val s = t.store
        val n = note("Gone soon")
        s.createItem(n)
        assertTrue(s.trashItem(n.id))
        assertFalse(s.trashItem(n.id))
        assertEquals(listOf(n.id), s.trash())
        assertTrue(s.itemsWithRole(Role.NOTE).isEmpty())
        assertTrue(s.restoreItem(n.id))
        assertEquals(listOf(n.id), s.itemsWithRole(Role.NOTE))
        s.trashItem(n.id)
        t.clock.now += PimStore.TRASH_KEEP_MS
        val again = PimStore(t.files, t.clock, CountingRandom(9), "/CrossPDA")
        assertEquals(1, again.open().purged)
        assertNull(again.getItem(n.id))
    }

    @Test
    fun deletingAnItemLabelsItsLinksMarkersAndBringBackRestoresThem() {
        val s = newStore().store
        val a = task("Order gravel")
        val b = note("Fence posts")
        s.createItem(a)
        s.createItem(b)
        assertTrue(s.attach(a.id, b.id))
        val link = s.linksOf(a.id).single()
        assertEquals(b.id, link.other)
        assertTrue(link.outgoing)
        assertEquals(a.id, s.linksOf(b.id).single().other)
        assertFalse(s.linksOf(b.id).single().outgoing)
        val linkBytes = s.log.find(link.link)!!.entry
        assertTrue(s.deleteItem(b.id))
        assertNull(s.getItem(b.id))
        val itemMarker = s.log.find(b.id)!!.entry
        assertTrue(itemMarker.isDeleted)
        assertTrue(itemMarker.fields.isEmpty()) // the item's own marker carries no label
        val marker = s.log.find(link.link)!!.entry
        assertTrue(marker.isDeleted)
        assertEquals(linkBytes.fields + Field(TAG_DELETED_WITH, b.id.bytes()), marker.fields)
        assertTrue(s.linksOf(a.id).isEmpty())
        // The hub's merge keeps the item: what its deletion took comes back.
        assertEquals(1, s.bringBack(b.id))
        val back = s.log.find(link.link)!!.entry
        assertFalse(back.isDeleted)
        assertEquals(linkBytes.fields, back.fields)
    }

    @Test
    fun deletingASeriesTakesItsChangedOccurrencesWithLabels() {
        val s = newStore().store
        val series = Item(title = "Training", roles = Role.EVENT, startDate = 20270105, startTime = 1080, repeatRule = "FREQ=WEEKLY")
        s.createItem(series)
        val occ = Item(title = "Training", roles = Role.EVENT, startDate = 20270112, startTime = 1020)
        s.createItem(occ)
        val linkId = RecordId.random(CountingRandom(500))
        assertNotNull(s.writeRecord(TYPE_LINK, linkId, encodeLink(Link(linkId, occ.id, series.id, LinkType.OccurrenceOf.code, originalDate = 20270112)).fields))
        assertTrue(s.deleteItem(series.id))
        val occMarker = s.log.find(occ.id)!!.entry
        assertTrue(occMarker.isDeleted)
        assertContentEquals(series.id.bytes(), occMarker.field(TAG_DELETED_WITH))
        assertContentEquals(occ.id.bytes(), s.log.find(linkId)!!.entry.field(TAG_DELETED_WITH)) // its own links name the occurrence
    }

    @Test
    fun bringingBackASeriesBringsBackItsChangedOccurrenceAndThatOccurrencesLink() {
        val s = newStore().store
        val series = Item(title = "Training", roles = Role.EVENT, startDate = 20270105, startTime = 1080, repeatRule = "FREQ=WEEKLY")
        s.createItem(series)
        val occ = Item(title = "Moved", roles = Role.EVENT, startDate = 20270112, startTime = 1020)
        s.createItem(occ)
        val linkId = RecordId.random(CountingRandom(700))
        s.writeRecord(TYPE_LINK, linkId, encodeLink(Link(linkId, occ.id, series.id, LinkType.OccurrenceOf.code, originalDate = 20270112)).fields)
        val occFields = s.log.find(occ.id)!!.entry.fields.filter { it.tag != TAG_FIELD_STAMPS }
        val linkFields = s.log.find(linkId)!!.entry.fields
        val seriesEntry = s.log.find(series.id)!!.entry
        assertTrue(s.deleteItem(series.id))
        // The hub keeps the series (its merge writes it again), then brings back what its deletion took.
        s.log.append { v, o -> seriesEntry.copy(origin = o, version = v, fields = withStamps(seriesEntry.fields, FieldStamps.fresh(v, o), o, TYPE_ITEM)) }
        s.refresh(series.id)
        assertEquals(2, s.bringBack(series.id))
        val occBack = s.log.find(occ.id)!!.entry
        assertFalse(occBack.isDeleted)
        assertEquals(occFields, occBack.fields.filter { it.tag != TAG_FIELD_STAMPS })
        val linkBack = s.log.find(linkId)!!.entry
        assertFalse(linkBack.isDeleted)
        assertEquals(linkFields, linkBack.fields)
        assertEquals(listOf(PimStore.LinkView(linkId, series.id, LinkType.OccurrenceOf, true, 20270112)), s.linksOf(occ.id))
        assertTrue(versionCompare(occBack.version, linkBack.version) < 0) // the item before its link
    }

    @Test
    fun aLabelGoesInTagOrderAndAnOversizedMarkerIsPlain() {
        val s = newStore().store
        val a = task("a"); val b = note("b"); val c = note("c")
        listOf(a, b, c).forEach { s.createItem(it) }
        val withHigh = RecordId.random(CountingRandom(800))
        s.writeRecord(TYPE_LINK, withHigh, encodeLink(Link(withHigh, a.id, b.id, 1, unknown = listOf(Field(65530, byteArrayOf(1))))).fields)
        val big = RecordId.random(CountingRandom(900))
        val linkFields = encodeLink(Link(big, a.id, c.id, 1)).fields
        val filler = ENTRY_MAX_SIZE - EntryCodec.encodedSize(Entry(TYPE_LINK, fields = linkFields)).toInt() - FIELD_HEADER_SIZE - 10
        assertTrue(s.writeRecord(TYPE_LINK, big, linkFields + Field(65530, ByteArray(filler))) != null)
        assertTrue(s.deleteItem(b.id))
        assertEquals(listOf(1, 2, 3, TAG_DELETED_WITH, 65530), s.log.find(withHigh)!!.entry.fields.map { it.tag })
        assertTrue(s.deleteItem(c.id))
        val plain = s.log.find(big)!!.entry
        assertTrue(plain.isDeleted)
        assertTrue(plain.fields.isEmpty()) // the labelled marker would pass 1 MiB
    }

    @Test
    fun anEntryWithAnUnknownFlagBitIsKeptButNotUsed() {
        val t = newStore()
        val n = note("flagged")
        t.store.createItem(n)
        val e = t.store.log.find(n.id)!!.entry
        t.store.log.append { v, o -> e.copy(flags = 0x80, origin = o, version = v) }
        val again = reopen(t)
        assertNull(again.getItem(n.id))
        assertEquals(0x80, again.log.find(n.id)!!.entry.flags)
    }

    @Test
    fun textThatIsNotValidUtf8KeepsItsBytesWhenNotEdited() {
        val t = newStore()
        val n = note("ok")
        t.store.createItem(n)
        val e = t.store.log.find(n.id)!!.entry
        val badTitle = byteArrayOf(0x41, 0xFF.toByte(), 0x42)
        t.store.log.append { v, o ->
            val f = e.fields.map { if (it.tag == ItemTag.TITLE) Field(ItemTag.TITLE, badTitle) else it }
            e.copy(origin = o, version = v, fields = withStamps(f, FieldStamps.fresh(v, o), o, TYPE_ITEM))
        }
        val s = reopen(t)
        t.clock.now += 1000
        val edit = s.getItem(n.id)!!.apply { body = "new body" }
        assertTrue(s.saveItem(edit))
        val saved = s.log.find(n.id)!!.entry
        assertContentEquals(badTitle, saved.field(ItemTag.TITLE))
        assertNull(FieldStamps.of(saved).listed[ItemTag.TITLE]) // not stamped as changed
    }

    @Test
    fun deletingAChangedOccurrenceExcludesItsDate() {
        val s = newStore().store
        val series = Item(title = "Training", roles = Role.EVENT, startDate = 20270105, startTime = 1080, repeatRule = "FREQ=WEEKLY")
        s.createItem(series)
        val occ = Item(title = "Moved", roles = Role.EVENT, startDate = 20270112, startTime = 1020)
        s.createItem(occ)
        val linkId = RecordId.random(CountingRandom(600))
        s.writeRecord(TYPE_LINK, linkId, encodeLink(Link(linkId, occ.id, series.id, LinkType.OccurrenceOf.code, originalDate = 20270112)).fields)
        assertTrue(s.deleteItem(occ.id))
        assertEquals(listOf(20270112), s.getItem(series.id)!!.excludedDates)
    }

    @Test
    fun notebooksFormATreeAndOnlyEmptyOnesGo() {
        val s = newStore().store
        val garden = s.createNotebook("Garden")!!
        val fence = s.createNotebook("Fence", garden)!!
        assertEquals(listOf(s.defaultNotebook(), garden), s.childNotebooks(RecordId.ZERO))
        assertEquals(listOf(fence), s.childNotebooks(garden))
        assertEquals(listOf(garden, fence), s.notebookPath(fence))
        val n = note("posts").apply { notebook = fence }
        s.createItem(n)
        assertEquals(listOf(n.id), s.itemsInNotebook(garden))
        assertTrue(s.itemsInNotebook(garden, onlyThis = true).isEmpty())
        assertEquals(listOf(n.id), s.notesInNotebook(fence))
        assertFalse(s.deleteNotebook(fence))
        assertFalse(s.deleteNotebook(s.defaultNotebook()))
        s.trashItem(n.id)
        s.deleteItem(n.id)
        assertTrue(s.deleteNotebook(fence))
        assertTrue(s.renameNotebook(garden, "Yard"))
        assertEquals("Yard", s.notebook(garden)!!.name)
    }

    @Test
    fun subtasksAreOrderedAndCyclesRefused() {
        val s = newStore().store
        val p = task("parent"); val c1 = task("one"); val c2 = task("two")
        listOf(p, c1, c2).forEach { s.createItem(it) }
        assertTrue(s.addSubtask(p.id, c1.id))
        assertTrue(s.addSubtask(p.id, c2.id))
        assertEquals(listOf(c1.id, c2.id), s.subtasks(p.id))
        assertEquals(p.id, s.parentOf(c1.id))
        assertFalse(s.addSubtask(c1.id, p.id))
        assertTrue(s.removeFromParent(c1.id))
        assertEquals(listOf(c2.id), s.subtasks(p.id))
    }

    @Test
    fun tagsAreUniqueIgnoringAsciiCase() {
        val s = newStore().store
        val a = note("a"); val b = note("b")
        s.createItem(a); s.createItem(b)
        assertTrue(s.tagItem(a.id, "Garden"))
        assertTrue(s.tagItem(b.id, "gARDEN"))
        assertEquals(1, s.allTags().size)
        val tag = s.tagsOf(a.id).single()
        assertEquals(setOf(a.id, b.id), s.itemsWithTag(tag).toSet())
        assertTrue(s.untagItem(a.id, tag))
        assertTrue(s.tagsOf(a.id).isEmpty())
        assertFalse(sameNameIgnoringCase("Straße", "STRASSE"))
    }

    // The firmware's test/pim_store/SearchTest.cpp, mirrored (spec pim-store search).
    @Test
    fun searchFindsWordsInAnyOrder() {
        val s = newStore().store
        val n = note("Garden", "Need posts for the fence")
        s.createItem(n)
        assertEquals(listOf(n.id), s.search("FENCE posts"))
        val t = task("Order gravel")
        s.createItem(t)
        assertEquals(listOf(t.id), s.search("gravel order"))
    }

    @Test
    fun searchPutsTitleMatchesFirst() {
        val ts = newStore()
        val s = ts.store
        val body = note("Path", "a gravel board along the edge")
        val t = task("Gravel delivery")
        s.createItem(body); s.createItem(t)
        ts.clock.now += 1000
        s.saveItem(s.item(body.id)!!.apply { this.body += "." }) // newer, but only a body match
        assertEquals(listOf(t.id, body.id), s.search("gravel"))
    }

    @Test
    fun searchNeedsEveryWord() {
        val s = newStore().store
        s.createItem(note("Garden", "mend the fence"))
        assertTrue(s.search("fence posts").isEmpty())
        assertTrue(s.search("   ").isEmpty())
    }

    @Test
    fun searchSplitsWordsAcrossTitleAndBodyAndSkipsTrash() {
        val s = newStore().store
        val n = note("Fence", "x".repeat(5000) + " posts")
        val trashed = note("Fence posts")
        s.createItem(n); s.createItem(trashed)
        assertTrue(s.trashItem(trashed.id))
        assertEquals(listOf(n.id), s.search("posts\tfence"))
    }

    @Test
    fun searchIgnoresOnlyAsciiCase() {
        val s = newStore().store
        val n = note("Zäune", "Pfähle kaufen")
        s.createItem(n)
        assertEquals(1, s.search("pfähle").size)
        assertEquals(listOf(n.id), s.search("zäune"))
        assertTrue(s.search("ZÄUNE").isEmpty())
    }

    @Test
    fun searchAndThePrivateFilter() {
        val s = newStore().store
        val pub = note("Shopping", "eggs and milk")
        val priv = note("Diary", "milk run").apply { isPrivate = true }
        s.createItem(pub); s.createItem(priv)
        assertEquals(listOf(pub.id), s.search("MILK"))
        assertEquals(listOf(pub.id), s.itemsWithRole(Role.NOTE))
        s.privateShown = true
        assertEquals(setOf(pub.id, priv.id), s.search("milk").toSet())
        assertEquals(2, s.itemsWithRole(Role.NOTE).size)
        s.privateShown = false
        assertEquals(2, s.itemsWithRole(Role.NOTE, PimStore.Hidden.Include).size)
        assertTrue(s.getItem(priv.id) != null) // still found by ID
    }

    @Test
    fun settingsAreaOneAndThePin() {
        val t = newStore()
        val s = t.store
        assertTrue(s.setCustomLabel(0, "Dog"))
        assertEquals("Dog", reopen(t).customLabel(0))
        assertNull(s.pin())
        // A store from before hub-sync: area 7 tag 4 counts while there is no area 13 record.
        val old = ByteArray(52) { 3 }
        assertTrue(s.writeSettings(SettingsArea.SECURITY, listOf(Field(4, old), Field(5, byteArrayOf(1)))))
        assertContentEquals(old, s.pin())
        assertNull(s.readSettings(SettingsArea.SHARED_SECURITY)) // the hub never migrates it by itself
        val pin = ByteArray(52) { 9 }
        assertTrue(s.setPin(pin))
        assertContentEquals(pin, s.pin())
        assertEquals(listOf(5), s.readSettings(SettingsArea.SECURITY)!!.map { it.tag })
        assertTrue(s.setPin(null))
        assertNull(s.pin()) // area 13 exists with no tag 1: no PIN
        assertTrue(FieldStamps.of(s.log.find(RecordId.settings(13))!!.entry).wasValid)
    }
}
