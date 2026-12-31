package org.crosspda.hub.store

/**
 * The hub's store (hub-sync design D2): the same log as the device, with
 * every live record decoded in memory. A port of the parts of
 * `lib/PimStore/include/PimStore.h` the hub needs; the merge engine
 * (hub-sync group 5) builds on [log], [applyReceived] and [FieldStamps].
 */
class PimStore(
    private val fs: StoreFiles,
    internal val wallClock: WallClock,
    private val random: RandomSource,
    val dir: String,
) {
    enum class Hidden { Skip, Include }

    data class OpenResult(
        val log: Log.OpenReport,
        val damagedFields: Int = 0,
        val purged: Int = 0,
        val compacted: Boolean = false,
        /** `restore.unfinished` is present: old and restored records are mixed; restoring again finishes the job. */
        val restoreUnfinished: Boolean = false,
    )

    data class LinkView(val link: RecordId, val other: RecordId, val type: LinkType, val outgoing: Boolean, val originalDate: Int)

    val clock = VersionClock(wallClock)
    val log = Log(fs, clock, random, dir)

    private val items = HashMap<RecordId, Item>()
    private val notebooks = HashMap<RecordId, Notebook>()
    private val tags = HashMap<RecordId, Tag>()
    private val links = HashMap<RecordId, Link>()
    private val linksFrom = HashMap<RecordId, MutableSet<RecordId>>()
    private val linksTo = HashMap<RecordId, MutableSet<RecordId>>()
    private var damagedFields = 0

    var lastError: ItemError = ItemError.None
        private set
    var privateShown: Boolean = false

    val writable: Boolean get() = log.writable
    val copyId: CopyId get() = log.copyId

    private fun now(): Long = wallClock.nowMs().coerceAtLeast(0)

    // --- Opening and the in-memory model ---

    fun open(): OpenResult {
        val report = log.open()
        rebuild()
        val unfinished = fs.exists(restoreUnfinishedPath)
        if (report.status == Log.OpenStatus.Failed) return OpenResult(report, restoreUnfinished = unfinished)
        var purged = 0
        var compacted = false
        if (writable) {
            purged = purgeTrash()
            if (log.shouldCompact()) compacted = log.compact()
        }
        return OpenResult(report, damagedFields, purged, compacted, unfinished)
    }

    internal val restoreUnfinishedPath: String get() = "$dir/restore.unfinished"
    internal val files: StoreFiles get() = fs

    private fun rebuild() {
        items.clear(); notebooks.clear(); tags.clear(); links.clear(); linksFrom.clear(); linksTo.clear()
        damagedFields = 0
        for ((id, slot) in log.slots) index(id, slot.entry)
    }

    private fun unindex(id: RecordId) {
        items.remove(id)
        notebooks.remove(id)
        tags.remove(id)
        links.remove(id)?.let { l ->
            linksFrom[l.from]?.remove(id)
            linksTo[l.to]?.remove(id)
        }
    }

    private fun index(id: RecordId, e: Entry) {
        unindex(id)
        // A marker, or a flag bit this version doesn't know: kept but not used (format, "Entry layout").
        if (e.flags != 0) return
        when (e.type) {
            TYPE_ITEM -> decodeItem(e).let { (item, wrong) -> items[id] = item; damagedFields += wrong }
            TYPE_NOTEBOOK -> decodeNotebook(e).let { (n, wrong) -> notebooks[id] = n; damagedFields += wrong }
            TYPE_TAG -> tags[id] = decodeTag(e).first
            TYPE_LINK -> decodeLink(e).let { (l, wrong) ->
                links[id] = l
                linksFrom.getOrPut(l.from) { HashSet() } += id
                linksTo.getOrPut(l.to) { HashSet() } += id
                damagedFields += wrong
            }
        }
    }

    /** Re-reads one record from the log index after it changed. */
    internal fun refresh(id: RecordId) {
        val slot = log.find(id)
        if (slot == null) unindex(id) else index(id, slot.entry)
    }

    // --- Writing records ---

    private fun stamped(type: Int) = type == TYPE_ITEM || type == TYPE_SETTINGS

    /** Writes a new version of a record, stamping items and settings by the writer's rule. */
    internal fun writeRecord(type: Int, id: RecordId, newFields: List<Field>): Entry? {
        val e = log.append { version, origin ->
            val stored = log.find(id)?.entry
            val fields = keepRawText(stored, newFields, type)
            val all = if (stamped(type)) {
                withStamps(fields, FieldStamps.forSave(stored, fields, version, origin, type), origin, type)
            } else {
                fields
            }
            Entry(type, 0, id, origin, version, all)
        } ?: return null
        refresh(id)
        return e
    }

    /**
     * Writes a deletion marker. With a [label] (tag 65521 or 65522 and an item
     * ID), the marker keeps the record's last fields with the label in tag
     * order; a plain marker if the record can't be read or the labelled one
     * would pass the entry size limit (format, "Labelled deletion markers").
     */
    internal fun deleteRecord(type: Int, id: RecordId, label: Pair<Int, RecordId>? = null): Boolean {
        val current = log.find(id)?.entry
        var fields = if (label == null || current == null || current.flags != 0) {
            emptyList()
        } else {
            val at = current.fields.indexOfFirst { it.tag > label.first }.let { if (it < 0) current.fields.size else it }
            current.fields.subList(0, at) + Field(label.first, label.second.bytes()) + current.fields.subList(at, current.fields.size)
        }
        if (EntryCodec.encodedSize(Entry(type, fields = fields)) > ENTRY_MAX_SIZE) fields = emptyList()
        log.append { version, origin -> Entry(type, FLAG_DELETED, id, origin, version, fields) } ?: return false
        refresh(id)
        return true
    }

    // --- Items ---

    fun item(id: RecordId): Item? = items[id]?.deepCopy()
    fun getItem(id: RecordId): Item? = item(id)

    private fun writeItem(item: Item, validate: Boolean): Boolean {
        lastError = ItemError.None
        if (!writable) return false
        normaliseItem(item)
        if (validate) {
            val err = validateItem(item)
            if (err != ItemError.None) {
                lastError = err
                return false
            }
        }
        val fields = encodeItemFields(item)
        if (EntryCodec.encodedSize(Entry(TYPE_ITEM, fields = fields)) + 1024 > ENTRY_MAX_SIZE) {
            lastError = ItemError.TooLarge
            return false
        }
        return writeRecord(TYPE_ITEM, item.id, fields) != null
    }

    /** Sets the ID, times and (if unset, for an item in a notebook) the default notebook. A failed create clears the ID. */
    fun createItem(item: Item): Boolean {
        item.id = RecordId.random(random)
        item.created = now()
        item.changed = item.created
        item.trashedAt = null
        if (item.notebook.isZero && inNotebook(item.roles)) item.notebook = defaultNotebook()
        if (item.has(Role.NOTE) && item.notePosition == 0L) item.notePosition = nextNotePosition(item.notebook)
        if (writeItem(item, true)) return true
        item.id = RecordId.ZERO
        return false
    }

    /**
     * Creates every one of [items] as [createItem] does each, checked first
     * and then written in one append ([Log.appendMany]): a refused item
     * or a failed write keeps none of them, every ID is cleared again and
     * [lastError] says why when an item was refused. A crash part-way
     * through the write can keep the leading items written whole, as a
     * received sync batch can.
     */
    fun createItems(items: List<Item>): Boolean {
        lastError = ItemError.None
        if (!writable || items.isEmpty()) return false
        val at = now()
        val positions = HashMap<RecordId, Long>()
        val builds = ArrayList<(Long, CopyId) -> Entry>()
        fun undo(): Boolean {
            for (item in items) item.id = RecordId.ZERO
            return false
        }
        for (item in items) {
            item.id = RecordId.random(random)
            item.created = at
            item.changed = at
            item.trashedAt = null
            if (item.notebook.isZero && inNotebook(item.roles)) item.notebook = defaultNotebook()
            if (item.has(Role.NOTE) && item.notePosition == 0L) {
                // Each new note after the one before it in the same notebook.
                val next = positions[item.notebook]?.plus(NOTE_GAP) ?: nextNotePosition(item.notebook)
                item.notePosition = next
                positions[item.notebook] = next
            }
            normaliseItem(item)
            val err = validateItem(item)
            if (err != ItemError.None) {
                lastError = err
                return undo()
            }
            val fields = encodeItemFields(item)
            if (EntryCodec.encodedSize(Entry(TYPE_ITEM, fields = fields)) + 1024 > ENTRY_MAX_SIZE) {
                lastError = ItemError.TooLarge
                return undo()
            }
            val id = item.id
            builds += { version, origin ->
                // As writeRecord writes a record with nothing stored yet.
                val kept = keepRawText(null, fields, TYPE_ITEM)
                Entry(TYPE_ITEM, 0, id, origin, version, withStamps(kept, FieldStamps.forSave(null, kept, version, origin, TYPE_ITEM), origin, TYPE_ITEM))
            }
        }
        val written = log.appendMany(builds) ?: return undo()
        for (e in written) refresh(e.id)
        return true
    }

    /**
     * Keeps the created time and the trash state; sets the changed time.
     * Refuses ([ItemError.FileChanged]) a change to a file item's fields or
     * to the file role (pim-projects D6).
     */
    fun saveItem(item: Item): Boolean {
        val current = items[item.id] ?: return false
        item.created = current.created
        item.changed = now()
        item.trashedAt = current.trashedAt
        if ((current.has(Role.FILE) || item.has(Role.FILE)) && !sameFileFields(current, item)) {
            lastError = ItemError.FileChanged
            return false
        }
        return writeItem(item, true)
    }

    private fun setTrashed(id: RecordId, trashed: Boolean, at: Long): Boolean {
        val item = item(id) ?: return false
        item.trashedAt = if (trashed) at else null
        return writeItem(item, false)
    }

    fun trashItem(id: RecordId): Boolean {
        val s = items[id] ?: return false
        return s.trashedAt == null && setTrashed(id, true, now())
    }

    fun restoreItem(id: RecordId): Boolean {
        val s = items[id] ?: return false
        return s.trashedAt != null && setTrashed(id, false, 0)
    }

    private fun occurrenceLinkOf(id: RecordId): Link? = linksFrom[id].orEmpty().mapNotNull { links[it] }
        .filter { it.type == LinkType.OccurrenceOf.code }.minByOrNull { it.id }

    /**
     * Deletes an item for good. Its links' markers, and its changed
     * occurrences' markers, are labelled with its ID (format, "Labelled
     * deletion markers"); its own marker carries no label.
     */
    fun deleteItem(id: RecordId): Boolean = deleteItem(id, null)

    private fun deleteItem(id: RecordId, takenBy: RecordId?): Boolean {
        val item = items[id] ?: return false
        if (!writable) return false
        // A series takes its changed occurrences, and a note its files (pim-projects D6); a taken
        // occurrence takes no occurrences, and a file takes nothing.
        if (takenBy == null) {
            val changed = linksTo[id].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.OccurrenceOf.code }.map { it.from }
            for (occurrence in changed) if (items[occurrence] != null && !deleteItem(occurrence, id)) return false
        }
        if (item.has(Role.NOTE) && !item.has(Role.FILE)) {
            for (file in attachmentsOf(id, Hidden.Include, trashed = true)) if (items[file] != null && !deleteItem(file, id)) return false
        }
        if (takenBy == null) {
            val link = occurrenceLinkOf(id)
            val series = link?.let { item(it.to) }
            if (series != null && series.repeatRule.isNotEmpty()) {
                if (link.originalDate !in series.excludedDates) series.excludedDates.add(link.originalDate)
                series.changed = now()
                if (!writeItem(series, false)) return false
            }
        }
        val touching = (linksFrom[id].orEmpty() + linksTo[id].orEmpty()).toList()
        for (l in touching) if (links[l] != null && !deleteRecord(TYPE_LINK, l, TAG_DELETED_WITH to id)) return false
        return deleteRecord(TYPE_ITEM, id, takenBy?.let { TAG_DELETED_WITH to it })
    }

    fun emptyTrash(): Int = trash(Hidden.Include).count { deleteItem(it) }

    /** Deletes items trashed 30 days ago or more; undated ones start their 30 days now. */
    fun purgeTrash(): Int {
        val t = now()
        if (t <= 0) return 0
        val trashed = items.values.filter { it.trashedAt != null }
        for (s in trashed.filter { it.trashedAt!! <= 0 }) setTrashed(s.id, true, t)
        return trashed.filter { it.trashedAt!! > 0 && it.trashedAt!! + TRASH_KEEP_MS <= t }.count { deleteItem(it.id) }
    }

    /**
     * Brings back what deleting item [itemId] took (format, "Labelled deletion
     * markers"; design D8): every record whose winning entry is a marker
     * labelled with it is written again from its kept fields, every field
     * stamped at the new version. Items come first, then links, and a
     * brought-back item (a changed occurrence) brings back its own labelled
     * links in turn. Returns the number of records written, or -1 if a write
     * failed (what was written stays; bringing back again finishes the job).
     */
    fun bringBack(itemId: RecordId): Int = bringBack(itemId, HashSet())

    private fun bringBack(itemId: RecordId, done: MutableSet<RecordId>): Int {
        if (!done.add(itemId)) return 0
        val labelled = log.slots.values.map { it.entry }.filter { e ->
            e.isDeleted && listOf(TAG_DELETED_WITH, TAG_SWEPT_FOR).any { t -> e.field(t)?.let { it.size == 16 && RecordId(it) == itemId } == true }
        }.sortedWith { a, b ->
            (if (a.type == TYPE_ITEM) 0 else 1).compareTo(if (b.type == TYPE_ITEM) 0 else 1).takeIf { it != 0 } ?: a.id.compareTo(b.id)
        }
        var n = 0
        for (m in labelled) {
            // A brought-back occurrence may already have brought this one back.
            if (log.find(m.id)?.entry != m) continue
            val kept = m.fields.filter {
                it.tag != TAG_DELETED_WITH && it.tag != TAG_SWEPT_FOR && it.tag != TAG_FIELD_STAMPS && !(m.type == TYPE_ITEM && it.tag in ItemTag.RETIRED)
            }
            val e = log.append { version, origin ->
                val f = if (stamped(m.type)) withStamps(kept, FieldStamps.fresh(version, origin), origin, m.type) else kept
                Entry(m.type, 0, m.id, origin, version, f)
            } ?: return -1
            refresh(e.id)
            n++
            if (e.type == TYPE_ITEM) {
                val more = bringBack(e.id, done)
                if (more < 0) return -1
                n += more
            }
        }
        return n
    }

    /** The series a changed occurrence belongs to (its "occurrence of" link), or null. */
    internal fun seriesOf(id: RecordId): RecordId? = occurrenceLinkOf(id)?.to

    // --- Private items ---

    /** Its own flag, or its series' for a changed occurrence. */
    fun privateItem(item: Item): Boolean {
        if (item.isPrivate) return true
        val series = occurrenceLinkOf(item.id)?.let { items[it.to] }
        return series?.isPrivate == true
    }

    fun hiddenPrivate(item: Item) = !privateShown && privateItem(item)

    private fun listed(item: Item, hidden: Hidden) = item.trashedAt == null && (hidden == Hidden.Include || !hiddenPrivate(item))

    /** Not trashed and, unless [hidden] is [Hidden.Include], not a hidden private item. */
    fun isListed(id: RecordId, hidden: Hidden = Hidden.Skip): Boolean = items[id]?.let { listed(it, hidden) } == true

    // --- Queries ---

    fun forEachItem(hidden: Hidden = Hidden.Skip, visit: (Item) -> Unit) {
        for (item in items.values) if (listed(item, hidden)) visit(item)
    }

    fun itemCount(): Int = items.size

    fun itemsWithRole(roleMask: Int, hidden: Hidden = Hidden.Skip): List<RecordId> =
        items.values.filter { listed(it, hidden) && it.roles and roleMask != 0 }.map { it.id }.sorted()

    fun trash(hidden: Hidden = Hidden.Skip): List<RecordId> =
        items.values.filter { it.trashedAt != null && (hidden == Hidden.Include || !hiddenPrivate(it)) }.map { it.id }.sorted()

    /** The notebook the item is shown in; zero for an item in no notebook ([inNotebook]), whatever its tag 6 holds. */
    fun notebookOf(item: Item): RecordId = when {
        !inNotebook(item.roles) -> RecordId.ZERO
        notebooks.containsKey(item.notebook) -> item.notebook
        else -> defaultNotebook()
    }

    private fun nextNotePosition(notebook: RecordId): Long =
        (items.values.filter { it.has(Role.NOTE) && notebookOf(it) == notebook }.maxOfOrNull { it.notePosition } ?: 0L)
            .coerceAtLeast(0) + NOTE_GAP

    fun notesInNotebook(notebook: RecordId, hidden: Hidden = Hidden.Skip): List<RecordId> =
        items.values.filter { listed(it, hidden) && it.has(Role.NOTE) && notebookOf(it) == notebook }
            .sortedWith(compareBy<Item>({ it.notePosition }, { it.created }, { it.id })).map { it.id }

    /**
     * Moves a note just before [before] in its notebook, or last if [before]
     * is zero; hidden notes keep their places. Trashed notes can't be moved.
     * If a write fails while the notebook is spaced out, the order may be
     * left partly changed (as on the device).
     */
    fun moveNoteBefore(id: RecordId, before: RecordId): Boolean {
        val moving = items[id] ?: return false
        if (!moving.has(Role.NOTE) || moving.trashedAt != null || id == before) return false
        val order = notesInNotebook(notebookOf(moving), Hidden.Include).filter { it != id }
        return placeBefore(order, id, before, { items[it]!!.notePosition }) { note, position ->
            val item = item(note)
            item != null && run {
                item.notePosition = position
                writeItem(item, false)
            }
        }
    }

    /** Items in a notebook and, unless [onlyThis], every notebook below it. */
    fun itemsInNotebook(id: RecordId, roleMask: Int = 0xFF, onlyThis: Boolean = false, hidden: Hidden = Hidden.Skip): List<RecordId> {
        val wanted = HashSet<RecordId>().apply { add(id) }
        if (!onlyThis) {
            val queue = ArrayDeque(listOf(id))
            while (queue.isNotEmpty()) for (c in childNotebooks(queue.removeFirst())) if (wanted.add(c)) queue += c
        }
        return items.values.filter { listed(it, hidden) && it.roles and roleMask != 0 && inNotebook(it.roles) && notebookOf(it) in wanted }
            .map { it.id }.sorted()
    }

    /**
     * Items holding every word of [query] (split at spaces, tabs and line
     * breaks) in the title or the body, ASCII case ignored, as the firmware's
     * PimStore::search: items whose title holds every word first, then by
     * last change, newest first.
     */
    fun search(query: String, hidden: Hidden = Hidden.Skip): List<RecordId> {
        val words = query.split(' ', '\t', '\n', '\r').filter { it.isNotEmpty() }.map { foldAscii(it) }
        if (words.isEmpty()) return emptyList()
        class Hit(val item: Item, val titleMatch: Boolean)
        val hits = items.values.mapNotNull { item ->
            if (!listed(item, hidden)) return@mapNotNull null
            val title = foldAscii(item.title)
            if (words.all { title.contains(it) }) return@mapNotNull Hit(item, true)
            val body = foldAscii(item.body)
            if (words.all { title.contains(it) || body.contains(it) }) Hit(item, false) else null
        }
        return hits.sortedWith(compareByDescending<Hit> { it.titleMatch }.thenByDescending { it.item.changed }.thenBy { it.item.id })
            .map { it.item.id }
    }

    /** [text] with only the ASCII letters A-Z lowered, as the firmware folds it. */
    private fun foldAscii(text: String): String = buildString(text.length) {
        for (c in text) append(if (c in 'A'..'Z') c + ('a' - 'A') else c)
    }

    // --- Notebooks ---

    fun notebook(id: RecordId): Notebook? = notebooks[id]

    fun childNotebooks(parent: RecordId): List<RecordId> = notebooks.values
        .filter { (if (notebooks.containsKey(it.parent)) it.parent else RecordId.ZERO) == parent }
        .sortedWith(compareBy<Notebook>({ it.position }, { it.name.encodeToByteArray().toHex() }, { it.id }))
        .map { it.id }

    fun notebookPath(id: RecordId): List<RecordId> {
        val path = ArrayList<RecordId>()
        var nb = notebooks[id]
        while (nb != null && nb.id !in path) {
            path += nb.id
            nb = notebooks[nb.parent]
        }
        return path.reversed()
    }

    fun createNotebook(name: String, parent: RecordId = RecordId.ZERO): RecordId? {
        if (!writable || (!parent.isZero && notebooks[parent] == null)) return null
        val siblings = childNotebooks(parent)
        val position = (siblings.mapNotNull { notebooks[it]?.position }.maxOrNull() ?: 0L) + POSITION_GAP
        val nb = Notebook(RecordId.random(random), name, parent, position)
        return if (writeRecord(TYPE_NOTEBOOK, nb.id, encodeNotebook(nb).fields) != null) nb.id else null
    }

    fun renameNotebook(id: RecordId, name: String): Boolean {
        val nb = notebooks[id] ?: return false
        return writeRecord(TYPE_NOTEBOOK, id, encodeNotebook(nb.copy(name = name)).fields) != null
    }

    /**
     * Moves a notebook under [parent] (zero = top level), just before the
     * sibling [before] or last if [before] is zero. Refuses a cycle.
     */
    fun moveNotebook(id: RecordId, parent: RecordId, before: RecordId): Boolean {
        if (notebooks[id] == null || id == parent || id == before) return false
        if (!parent.isZero && (notebooks[parent] == null || id in notebookPath(parent))) return false
        val siblings = childNotebooks(parent).filter { it != id }
        return placeBefore(siblings, id, before, { notebooks[it]!!.position }) { other, position ->
            val nb = notebooks[other]!!.copy(position = position).let { if (other == id) it.copy(parent = parent) else it }
            writeRecord(TYPE_NOTEBOOK, other, encodeNotebook(nb).fields) != null
        }
    }

    /** Only an empty notebook that is not the default can be deleted. */
    fun deleteNotebook(id: RecordId): Boolean {
        if (notebooks[id] == null || id == defaultNotebook()) return false
        if (childNotebooks(id).isNotEmpty() || itemsInNotebook(id, 0xFF, true, Hidden.Include).isNotEmpty()) return false
        return deleteRecord(TYPE_NOTEBOOK, id)
    }

    /**
     * Inbox adoption on a pairing's first session (hub-sync design D13): every
     * item of [from] (trashed and private ones too) and every child notebook
     * moves to [to], keeping their times, then [from] is deleted. Items in no
     * notebook ([inNotebook]: projects and files) are left as they are.
     * The caller writes area 1. False if a write failed (what was moved stays
     * moved).
     */
    internal fun adoptNotebook(from: RecordId, to: RecordId): Boolean {
        if (from == to || notebooks[to] == null) return false
        for (id in items.values.filter { it.notebook == from && inNotebook(it.roles) }.map { it.id }.sorted()) {
            val item = item(id) ?: continue
            item.notebook = to
            if (!writeItem(item, false)) return false
        }
        for (nb in notebooks.values.filter { it.parent == from }.sortedBy { it.id }) {
            if (writeRecord(TYPE_NOTEBOOK, nb.id, encodeNotebook(nb.copy(parent = to)).fields) == null) return false
        }
        return notebooks[from] == null || deleteRecord(TYPE_NOTEBOOK, from)
    }

    /** Creates a notebook named [inboxName] as the default when there is none. */
    fun ensureDefaultNotebook(inboxName: String): Boolean {
        if (notebooks[defaultNotebook()] != null) return true
        if (!writable) return false
        val top = childNotebooks(RecordId.ZERO)
        val chosen = top.firstOrNull() ?: createNotebook(inboxName) ?: return false
        return setDefaultNotebook(chosen)
    }

    // --- Settings (one record per area; fields kept as raw tagged values) ---

    fun readSettings(area: Int): List<Field>? {
        val e = log.find(RecordId.settings(area))?.entry ?: return null
        if (e.flags != 0 || e.type != TYPE_SETTINGS) return null
        return e.fields.filter { it.tag != TAG_FIELD_STAMPS }
    }

    fun writeSettings(area: Int, fields: List<Field>): Boolean =
        writeRecord(TYPE_SETTINGS, RecordId.settings(area), fields.sortedBy { it.tag }) != null

    private fun setSetting(area: Int, tag: Int, value: ByteArray?): Boolean {
        val fields = readSettings(area).orEmpty().filter { it.tag != tag }.toMutableList()
        if (value != null) fields += Field(tag, value)
        return writeSettings(area, fields)
    }

    fun defaultNotebook(): RecordId =
        readSettings(SettingsArea.STORE)?.lastOrNull { it.tag == 1 && it.value.size == 16 }?.let { RecordId(it.value) } ?: RecordId.ZERO

    fun setDefaultNotebook(id: RecordId): Boolean = notebooks[id] != null && setSetting(SettingsArea.STORE, 1, id.bytes())

    /** Custom contact label 0-3 (area 1 tags 2-5), or empty for the app's default. */
    fun customLabel(index: Int): String =
        readSettings(SettingsArea.STORE)?.lastOrNull { it.tag == 2 + index }?.value?.decodeToString() ?: ""

    fun setCustomLabel(index: Int, label: String): Boolean {
        require(index in 0..3)
        return setSetting(SettingsArea.STORE, 2 + index, label.takeIf { it.isNotEmpty() }?.encodeToByteArray())
    }

    /**
     * The PIN in its stored form: area 13 tag 1 if an area 13 record exists
     * (absent = none), otherwise area 7 tag 4 (stores from before hub-sync).
     */
    fun pin(): ByteArray? {
        readSettings(SettingsArea.SHARED_SECURITY)?.let { s -> return s.lastOrNull { it.tag == 1 }?.value }
        return readSettings(SettingsArea.SECURITY)?.lastOrNull { it.tag == 4 }?.value
    }

    /**
     * Every stored PIN field, in stored order, from the same place as [pin]:
     * empty means no PIN. An unreadable one still counts as a PIN that
     * matches nothing (device `TypingSettings::hasPin`); see [Pin.check].
     */
    fun pinValues(): List<ByteArray> {
        readSettings(SettingsArea.SHARED_SECURITY)?.let { s -> return s.filter { it.tag == 1 }.map { it.value } }
        return readSettings(SettingsArea.SECURITY)?.filter { it.tag == 4 }?.map { it.value }.orEmpty()
    }

    /** What [savePin] did. */
    enum class PinSave { Saved, SavedOldCopyLeft, NotSaved }

    /**
     * Sets or removes ([pin] null) the PIN: writes area 13, keeping its other
     * fields (device `saveTyping`, PimSettings.cpp), then drops area 7's old
     * copy. [PinSave.SavedOldCopyLeft]: the new PIN counts (area 13 wins) but
     * area 7's copy couldn't be dropped. The hub calls this only when its user
     * changes the PIN (design D13).
     */
    fun savePin(pin: ByteArray?): PinSave {
        val current = readSettings(SettingsArea.SHARED_SECURITY)
        val wanted = current.orEmpty().filter { it.tag != 1 }.toMutableList()
        if (pin != null) wanted.add(0, Field(1, pin)) // the readable one first; writeSettings keeps tag order
        val same = current != null && current.size == wanted.size &&
            current.sortedBy { it.tag }.zip(wanted.sortedBy { it.tag }).all { (a, b) -> a.tag == b.tag && a.value.contentEquals(b.value) }
        if (!same && !writeSettings(SettingsArea.SHARED_SECURITY, wanted)) return PinSave.NotSaved
        val security = readSettings(SettingsArea.SECURITY) ?: return PinSave.Saved
        if (security.none { it.tag == 4 }) return PinSave.Saved
        return if (writeSettings(SettingsArea.SECURITY, security.filter { it.tag != 4 })) PinSave.Saved else PinSave.SavedOldCopyLeft
    }

    /** [savePin], true unless area 13 wasn't written. */
    fun setPin(pin: ByteArray?): Boolean = savePin(pin) != PinSave.NotSaved

    // --- Links ---

    private fun visible(id: RecordId): Boolean = tags.containsKey(id) || items[id]?.let { it.trashedAt == null } == true

    /** Links of known types whose other end exists and isn't trashed. */
    fun linksOf(id: RecordId): List<LinkView> {
        val out = ArrayList<LinkView>()
        for (outgoing in listOf(true, false)) {
            for (linkId in (if (outgoing) linksFrom[id] else linksTo[id]).orEmpty().sorted()) {
                val l = links[linkId] ?: continue
                val type = LinkType.of(l.type) ?: continue
                val other = if (outgoing) l.to else l.from
                if (!visible(other)) continue
                out += LinkView(linkId, other, type, outgoing, l.originalDate)
            }
        }
        return out
    }

    private fun linkBetween(from: RecordId, to: RecordId, type: LinkType): Link? =
        linksFrom[from].orEmpty().mapNotNull { links[it] }.filter { it.to == to && it.type == type.code }.minByOrNull { it.id }

    private fun writeLink(l: Link): Boolean = writeRecord(TYPE_LINK, l.id, encodeLink(l).fields) != null

    fun attach(to: RecordId, attached: RecordId): Boolean {
        if (to == attached || items[to] == null || items[attached] == null) return false
        if (linkBetween(to, attached, LinkType.Attached) != null) return true
        return writeLink(Link(RecordId.random(random), to, attached, LinkType.Attached.code))
    }

    fun removeLink(link: RecordId): Boolean = links[link] != null && deleteRecord(TYPE_LINK, link)

    private fun parentLink(child: RecordId): Link? =
        linksFrom[child].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.SubtaskOf.code }.minByOrNull { it.id }

    /** All zeros if none (a trashed parent's subtasks show as top level). */
    fun parentOf(child: RecordId): RecordId = parentLink(child)?.to?.takeIf { visible(it) } ?: RecordId.ZERO

    fun subtasks(parent: RecordId, hidden: Hidden = Hidden.Skip): List<RecordId> =
        linksTo[parent].orEmpty().mapNotNull { links[it] }
            .filter { it.type == LinkType.SubtaskOf.code && parentLink(it.from)?.id == it.id }
            .filter { s -> items[s.from]?.let { listed(it, hidden) } == true }
            .sortedWith(compareBy<Link>({ it.position }, { it.id })).map { it.from }

    /** Makes [child] the last subtask of [parent]; a subtask under another parent moves. Both must be tasks. */
    fun addSubtask(parent: RecordId, child: RecordId): Boolean {
        val p = items[parent] ?: return false
        val c = items[child] ?: return false
        if (parent == child || !p.has(Role.TASK) || !c.has(Role.TASK)) return false
        var up = parent
        val seen = HashSet<RecordId>()
        while (!up.isZero && seen.add(up)) {
            if (up == child) return false // would make a cycle
            up = parentLink(up)?.to ?: RecordId.ZERO
        }
        for (old in linksFrom[child].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.SubtaskOf.code }) {
            if (!deleteRecord(TYPE_LINK, old.id)) return false
        }
        val position = (subtasks(parent, Hidden.Include).mapNotNull { s -> parentLink(s)?.position }.maxOrNull() ?: 0L) + POSITION_GAP
        return writeLink(Link(RecordId.random(random), child, parent, LinkType.SubtaskOf.code, position))
    }

    fun removeFromParent(child: RecordId): Boolean {
        val l = parentLink(child) ?: return false
        return deleteRecord(TYPE_LINK, l.id)
    }

    // --- Projects and attachments (pim-projects D3, D6) ---

    /** A task, event, note or contact, never a project or a file. */
    private fun canBeMember(item: Item) = item.roles and MEMBER_ROLES != 0 && item.roles and NO_NOTEBOOK_ROLES == 0

    /**
     * Makes [member] belong to [project]. Refused unless [member] is a task,
     * event, note or contact (not a project or a file), [project] has the
     * project role, and neither is in the trash. True if it already belongs.
     */
    fun addToProject(member: RecordId, project: RecordId): Boolean {
        val m = items[member] ?: return false
        val p = items[project] ?: return false
        if (member == project || !canBeMember(m) || !p.has(Role.PROJECT) || m.trashedAt != null || p.trashedAt != null) return false
        if (linkBetween(member, project, LinkType.InProject) != null) return true
        return writeLink(Link(RecordId.random(random), member, project, LinkType.InProject.code))
    }

    /** Deletes every "in project" link from [member] to [project] (synced copies may have made two); false if there was none. */
    fun removeFromProject(member: RecordId, project: RecordId): Boolean {
        val found = linksFrom[member].orEmpty().mapNotNull { links[it] }.filter { it.to == project && it.type == LinkType.InProject.code }
        for (l in found.sortedBy { it.id }) if (!deleteRecord(TYPE_LINK, l.id)) return false
        return found.isNotEmpty()
    }

    /** The file's "attachment of" link that counts (the lowest ID), or null. */
    private fun attachmentLink(file: RecordId): Link? =
        linksFrom[file].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.AttachmentOf.code }.minByOrNull { it.id }

    /**
     * Attaches [file] to [note]. Refused unless [file] has the file role and
     * no note role, [note] has the note role and neither is in the trash; a
     * file has one note, so true only if it is already on this one.
     */
    fun attachFile(file: RecordId, note: RecordId): Boolean {
        val f = items[file] ?: return false
        val n = items[note] ?: return false
        if (file == note || !f.has(Role.FILE) || f.has(Role.NOTE) || !n.has(Role.NOTE) || f.trashedAt != null || n.trashedAt != null) return false
        attachmentLink(file)?.let { return it.to == note }
        return writeLink(Link(RecordId.random(random), file, note, LinkType.AttachmentOf.code))
    }

    /** The projects [member] belongs to (shown ones, not in the trash), sorted by ID; two links for one pair count once. */
    fun projectsOf(member: RecordId, hidden: Hidden = Hidden.Skip): List<RecordId> =
        linksFrom[member].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.InProject.code }.map { it.to }
            .filter { p -> items[p]?.let { it.has(Role.PROJECT) && listed(it, hidden) } == true }.distinct().sorted()

    /** The members of [project] (shown ones, not in the trash), sorted by ID; two links for one pair count once. */
    fun membersOf(project: RecordId, hidden: Hidden = Hidden.Skip): List<RecordId> =
        linksTo[project].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.InProject.code }.map { it.from }
            .filter { m -> items[m]?.let { canBeMember(it) && listed(it, hidden) } == true }.distinct().sorted()

    /** The files attached to [note], sorted by ID: those whose counting link names it. Files are never trashed by themselves. */
    fun attachmentsOf(note: RecordId, hidden: Hidden = Hidden.Skip): List<RecordId> = attachmentsOf(note, hidden, trashed = false)

    private fun attachmentsOf(note: RecordId, hidden: Hidden, trashed: Boolean): List<RecordId> =
        linksTo[note].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.AttachmentOf.code && attachmentLink(it.from)?.id == it.id }
            .map { it.from }
            .filter { f -> items[f]?.let { it.has(Role.FILE) && (trashed || listed(it, hidden)) } == true }.distinct().sorted()

    /**
     * Creates file item [file] (file role, its fields in [Item.unknown]) and
     * its "attachment of" link to [note] in one append, so a cut never leaves
     * the file without its link for the sweep to take. The note must be a
     * live note. A failed create clears the ID; [lastError] says why when
     * the item was refused. The hub attaches files only through this.
     */
    fun createAttachedFile(file: Item, note: RecordId): Boolean {
        lastError = ItemError.None
        val n = items[note]
        if (!writable || n == null || !n.has(Role.NOTE) || n.has(Role.FILE) || n.trashedAt != null || !file.has(Role.FILE) || file.has(Role.NOTE)) {
            return false
        }
        if (fileInfo(file) == null) return false
        file.id = RecordId.random(random)
        file.created = now()
        file.changed = file.created
        file.trashedAt = null
        normaliseItem(file)
        val err = validateItem(file)
        if (err != ItemError.None) {
            lastError = err
            file.id = RecordId.ZERO
            return false
        }
        val fields = encodeItemFields(file)
        if (EntryCodec.encodedSize(Entry(TYPE_ITEM, fields = fields)) + 1024 > ENTRY_MAX_SIZE) {
            lastError = ItemError.TooLarge
            file.id = RecordId.ZERO
            return false
        }
        val fileId = file.id
        val link = Link(RecordId.random(random), fileId, note, LinkType.AttachmentOf.code)
        val written = log.appendMany(
            listOf(
                { version, origin ->
                    val kept = keepRawText(null, fields, TYPE_ITEM)
                    Entry(TYPE_ITEM, 0, fileId, origin, version, withStamps(kept, FieldStamps.forSave(null, kept, version, origin, TYPE_ITEM), origin, TYPE_ITEM))
                },
                { version, origin -> Entry(TYPE_LINK, 0, link.id, origin, version, encodeLink(link).fields) },
            ),
        )
        if (written == null) {
            file.id = RecordId.ZERO
            return false
        }
        for (e in written) refresh(e.id)
        return true
    }

    /** The note [file] is attached to (its counting link), or zero. */
    fun noteOf(file: RecordId): RecordId = attachmentLink(file)?.to ?: RecordId.ZERO

    // --- Repeating tasks ---

    /** The latest due date before [today] not yet handled, and the first from [today] on; 0 when none. */
    data class TaskDue(val missed: Int = 0, val next: Int = 0)

    /** A repeating task's due dates; both 0 for any other item or when [today] is 0. */
    fun taskDue(id: RecordId, today: Int): TaskDue {
        val item = items[id] ?: return TaskDue()
        if (!item.has(Role.TASK) || item.repeatRule.isEmpty() || today == 0) return TaskDue()
        val rule = RepeatRule.parse(item.repeatRule) ?: return TaskDue()
        // As the device's repeat index: an event's start, else the due date.
        val start = if (item.has(Role.EVENT) && item.startDate != 0) item.startDate else item.dueDate ?: return TaskDue()
        val lastHandled = item.lastHandled ?: 0
        val missed = previousOccurrence(rule, start, addDays(today, -1)).takeIf { it > lastHandled } ?: 0
        val after = if (lastHandled >= today) addDays(lastHandled, 1) else today
        return TaskDue(missed, nextOccurrence(rule, start, after))
    }

    /** Completes or skips the missed occurrence if there is one, else the next. */
    fun handleTaskOccurrence(id: RecordId, today: Int, completed: Boolean): Boolean {
        val due = taskDue(id, today)
        val target = if (due.missed != 0) due.missed else due.next
        if (target == 0) return false
        val item = item(id) ?: return false
        item.lastHandled = target
        item.changed = now()
        if (completed) item.completedAt = item.changed
        return writeItem(item, false)
    }

    // --- Repeating events (port of PimRepeats.cpp) ---

    /**
     * One occurrence of an event on the calendar: [date] to [endDate]
     * (inclusive); [series] is the series of a repeat or a changed
     * occurrence, zero for a single event. [eventDate] is the start date in
     * the event's own zone, which names the occurrence (opening, editing); it
     * equals [date] unless a view moved it to another zone's days.
     */
    data class Occurrence(
        val item: RecordId, val date: Int, val endDate: Int, val startTime: Int?, val endTime: Int?,
        val repeating: Boolean, val series: RecordId, val eventDate: Int = date,
    )

    private class Repeat(val rule: RepeatRule, val start: Int, val spanDays: Int, val excluded: List<Int>)

    /** As the device's repeat index: a rule it reads and a start (an event's, else a task's due date). */
    private fun repeatOf(item: Item): Repeat? {
        if (item.repeatRule.isEmpty()) return null
        val rule = RepeatRule.parse(item.repeatRule) ?: return null
        if (item.has(Role.EVENT) && item.startDate != 0) {
            val end = item.endDate ?: item.startDate
            val span = if (end > item.startDate) dayNumber(end) - dayNumber(item.startDate) else 0
            return Repeat(rule, item.startDate, span, item.excludedDates)
        }
        val due = item.dueDate
        return if (item.has(Role.TASK) && due != null) Repeat(rule, due, 0, item.excludedDates) else null
    }

    /** The series' dates replaced by changed occurrences; a trashed changed occurrence still replaces its date. */
    private fun replacedDates(series: RecordId): List<Int> = linksTo[series].orEmpty().mapNotNull { links[it] }
        .filter { it.type == LinkType.OccurrenceOf.code && items[it.from] != null && occurrenceLinkOf(it.from)?.id == it.id }
        .map { it.originalDate }

    /**
     * Occurrences overlapping [from]..[to], single events included, by date,
     * then start time (untimed last), then item; a series leaves out excluded
     * dates and dates replaced by changed occurrences. With [only], just the
     * events in it and the changed occurrences of series in it.
     */
    fun eventOccurrences(from: Int, to: Int, hidden: Hidden = Hidden.Skip, only: Set<RecordId>? = null): List<Occurrence> {
        val out = ArrayList<Occurrence>()
        for (item in items.values) {
            if (!listed(item, hidden) || !item.has(Role.EVENT)) continue
            if (only != null && item.id !in only && occurrenceLinkOf(item.id)?.to !in only) continue
            val repeat = repeatOf(item)
            if (repeat == null) {
                val link = occurrenceLinkOf(item.id)
                // A changed occurrence hides with its series while that is in the trash.
                val series = link?.let { items[it.to] }
                if (series != null && !listed(series, hidden)) continue
                val end = item.endDate ?: item.startDate
                if (item.startDate <= to && from <= end) {
                    out += Occurrence(item.id, item.startDate, end, item.startTime, item.endTime, false, link?.to ?: RecordId.ZERO)
                }
                continue
            }
            val lower = addDays(from, -repeat.spanDays)
            val skip = replacedDates(item.id) + repeat.excluded.filter { it in lower..to }
            for (date in occurrences(repeat.rule, repeat.start, repeat.spanDays, from, to, skip)) {
                out += Occurrence(item.id, date, addDays(date, repeat.spanDays), item.startTime, item.endTime, true, item.id)
            }
        }
        return out.sortedWith(compareBy<Occurrence>({ it.date }, { it.startTime ?: NO_TIME }, { it.item }))
    }

    /** Events, single or repeating, with an occurrence covering [date]. */
    fun eventsOn(date: Int): List<RecordId> = eventOccurrences(date, date).map { it.item }.distinct()

    /** [date] is an occurrence [series] still gives (not excluded or replaced). */
    fun producesDate(series: RecordId, date: Int): Boolean {
        val repeat = items[series]?.let { repeatOf(it) } ?: return false
        if (date == 0) return false
        return date in occurrences(repeat.rule, repeat.start, 0, date, date, repeat.excluded + replacedDates(series))
    }

    /** Deletes one occurrence: its date is excluded from the series (a changed occurrence on that date is deleted instead). */
    fun deleteOccurrence(series: RecordId, date: Int): Boolean {
        val item = items[series] ?: return false
        if (repeatOf(item) == null) return false
        val changed = linksTo[series].orEmpty().mapNotNull { links[it] }
            .firstOrNull { it.type == LinkType.OccurrenceOf.code && it.originalDate == date && items[it.from] != null }
        if (changed != null) return deleteItem(changed.from)
        // Only a date the series gives: a bad excluded date would block every later edit of the series.
        if (!producesDate(series, date)) return false
        val copy = item(series) ?: return false
        copy.excludedDates.add(date)
        copy.changed = now()
        return writeItem(copy, false)
    }

    /** The changed occurrence that replaces [series]' [date] (trashed ones too, as they still replace it), or null. */
    fun changedOccurrence(series: RecordId, date: Int): RecordId? = linksTo[series].orEmpty().mapNotNull { links[it] }
        .firstOrNull { it.type == LinkType.OccurrenceOf.code && it.originalDate == date && items[it.from] != null && occurrenceLinkOf(it.from)?.id == it.id }
        ?.from

    /** A copy of the series as a single event on [date], to edit and pass to [changeOccurrence]; null if it isn't a repeating event. */
    fun occurrenceTemplate(series: RecordId, date: Int): Item? {
        val source = items[series] ?: return null
        val repeat = repeatOf(source) ?: return null
        if (!source.has(Role.EVENT)) return null
        val out = source.deepCopy()
        out.id = RecordId.ZERO
        out.roles = Role.EVENT // a changed occurrence is a separate event
        normaliseItem(out)
        out.startDate = date
        if (out.endDate != null) out.endDate = addDays(date, repeat.spanDays)
        out.repeatRule = ""
        out.excludedDates = mutableListOf()
        out.unknown = mutableListOf()
        return out
    }

    /** Creates [changed] as a separate event linked to the series in place of its occurrence on [date]. */
    fun changeOccurrence(series: RecordId, date: Int, changed: Item): Boolean {
        val source = items[series] ?: return false
        if (repeatOf(source) == null || source.trashedAt != null) return false
        if (!producesDate(series, date) || changed.repeatRule.isNotEmpty() || !changed.has(Role.EVENT)) return false
        changed.roles = Role.EVENT // a changed occurrence is only an event
        if (!createItem(changed)) return false
        val link = Link(RecordId.random(random), changed.id, series, LinkType.OccurrenceOf.code, originalDate = date)
        if (writeLink(link)) return true
        deleteItem(changed.id) // don't leave a stray copy beside the series (it has no occurrence link)
        return false
    }

    /** After the whole series moved: its changed occurrences replace the moved dates, [move] giving each original date's new date. */
    fun shiftOccurrences(series: RecordId, move: (Int) -> Int): Boolean {
        val item = items[series] ?: return false
        if (repeatOf(item) == null) return false
        val moved = linksTo[series].orEmpty().mapNotNull { links[it] }.filter { it.type == LinkType.OccurrenceOf.code }
        for (link in moved) {
            val date = move(link.originalDate)
            if (date != link.originalDate && !writeLink(link.copy(originalDate = date))) return false
        }
        return true
    }

    /** A task due on [date], shown on [shownOn] ([date], or today when carried). */
    data class DueTask(val task: RecordId, val date: Int, val shownOn: Int, val repeating: Boolean)

    /**
     * The calendar's tasks from [from] to [to] (inclusive), in no particular
     * order: each dated task on its due date, done or not; a repeating task
     * on each rule date after the last one handled, but before [today] only
     * on the latest missed one; an undone task due earlier also on [today].
     * [today] 0: no missed rule and no carrying.
     */
    fun tasksDueBetween(from: Int, to: Int, today: Int): List<DueTask> {
        val out = ArrayList<DueTask>()
        if (from == 0 || to < from) return out
        for (item in items.values) {
            val due = item.dueDate
            if (!listed(item, Hidden.Skip) || !item.has(Role.TASK) || due == null || due == 0) continue
            val repeat = repeatOf(item)
            if (repeat == null) {
                if (due in from..to) out += DueTask(item.id, due, due, false)
                val carried = !item.done && due < today
                if (carried && today in from..to) out += DueTask(item.id, due, today, false)
                continue
            }
            val lastHandled = item.lastHandled ?: 0
            var first = if (lastHandled >= from) addDays(lastHandled, 1) else from
            if (today != 0 && first < today) {
                // Before today only the latest missed date counts.
                val missed = taskDue(item.id, today).missed
                if (missed != 0 && missed >= first && missed <= to) out += DueTask(item.id, missed, missed, true)
                first = today
            }
            for (date in occurrences(repeat.rule, repeat.start, 0, first, to)) out += DueTask(item.id, date, date, true)
        }
        return out
    }

    // --- Tags ---

    fun tag(id: RecordId): Tag? = tags[id]
    fun allTags(): List<RecordId> = tags.keys.sorted()

    /** The tag of that name (ignoring ASCII case); the lowest ID if synced copies made two. */
    fun tagNamed(name: String): RecordId? = tags.values.filter { sameNameIgnoringCase(it.name, name) }.minByOrNull { it.id }?.id

    fun tagItem(item: RecordId, name: String): Boolean {
        if (items[item] == null || name.isEmpty()) return false
        val tagId = tagNamed(name) ?: RecordId.random(random).also { id ->
            if (writeRecord(TYPE_TAG, id, encodeTag(Tag(id, name)).fields) == null) return false
        }
        if (linkBetween(item, tagId, LinkType.HasTag) != null) return true
        return writeLink(Link(RecordId.random(random), item, tagId, LinkType.HasTag.code))
    }

    fun untagItem(item: RecordId, tag: RecordId): Boolean {
        val l = linkBetween(item, tag, LinkType.HasTag) ?: return false
        return deleteRecord(TYPE_LINK, l.id)
    }

    fun tagsOf(item: RecordId): List<RecordId> =
        linksOf(item).filter { it.type == LinkType.HasTag && it.outgoing && tags.containsKey(it.other) }.map { it.other }

    fun itemsWithTag(tag: RecordId): List<RecordId> =
        linksOf(tag).filter { it.type == LinkType.HasTag && !it.outgoing && items.containsKey(it.other) }.map { it.other }

    companion object {
        const val TRASH_KEEP_MS = 30L * 24 * 60 * 60 * 1000
        const val NOTE_GAP = 1024L
        private const val MEMBER_ROLES = Role.NOTE or Role.TASK or Role.EVENT or Role.CONTACT
        const val POSITION_GAP = 1024L
        /** Sorts untimed occurrences after timed ones, as the device's kNoTime. */
        const val NO_TIME = 0xFFFF
    }
}

object SettingsArea {
    const val STORE = 1
    const val SECURITY = 7
    const val SHARED_SECURITY = 13
}

/**
 * Puts [moving] just before [before] in [order] (which leaves it out), or
 * last if [before] is zero, by giving it a position halfway between its new
 * neighbours. Without room there, the whole list is spaced out again first.
 */
private fun placeBefore(
    order: List<RecordId>, moving: RecordId, before: RecordId, get: (RecordId) -> Long, set: (RecordId, Long) -> Boolean,
): Boolean {
    val k = if (before.isZero) order.size else order.indexOf(before).also { if (it < 0) return false }
    val gap = PimStore.POSITION_GAP
    var low = if (k == 0) 0L else get(order[k - 1])
    var high = if (k == order.size) (if (low < Long.MAX_VALUE - 2 * gap) low + 2 * gap else low) else get(order[k])
    // Unsigned difference: damaged positions may be far apart or out of order.
    fun room() = high > low && (high.toULong() - low.toULong()) >= 2uL
    if (!room()) {
        for ((i, id) in order.withIndex()) if (!set(id, (i + 1) * gap)) return false
        low = k * gap
        high = low + if (k == order.size) 2 * gap else gap
    }
    return set(moving, low + ((high.toULong() - low.toULong()) / 2uL).toLong())
}
