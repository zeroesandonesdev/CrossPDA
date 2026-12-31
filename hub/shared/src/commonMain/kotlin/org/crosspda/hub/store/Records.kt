package org.crosspda.hub.store

// Notebooks, tags and links (docs/pim-record-format.md; port of
// lib/PimStore/src/PimRecords.cpp). They carry no field stamps.

data class Notebook(
    val id: RecordId,
    val name: String = "",
    val parent: RecordId = RecordId.ZERO,
    val position: Long = 0,
    val unknown: List<Field> = emptyList(),
)

data class Tag(val id: RecordId, val name: String = "", val unknown: List<Field> = emptyList())

enum class LinkType(val code: Int) {
    Attached(1), SubtaskOf(2), OccurrenceOf(3), HasTag(4),
    /** From a member (task, event, note or contact) to its project (pim-projects D3). */
    InProject(5),
    /** From a file item to its note (D6). */
    AttachmentOf(6);

    companion object {
        fun of(code: Int) = entries.firstOrNull { it.code == code }
    }
}

data class Link(
    val id: RecordId,
    val from: RecordId = RecordId.ZERO,
    val to: RecordId = RecordId.ZERO,
    /** A [LinkType] code; unknown types are kept but not shown. */
    val type: Int = 0,
    val position: Long = 0,
    val originalDate: Int = 0,
    val unknown: List<Field> = emptyList(),
)

private fun MutableList<Field>.id(tag: Int, id: RecordId) {
    if (!id.isZero) add(Field(tag, id.bytes()))
}

private fun finish(fields: MutableList<Field>, unknown: List<Field>): List<Field> {
    fields += unknown
    return fields.sortedBy { it.tag }
}

fun encodeNotebook(n: Notebook): Entry {
    val f = ArrayList<Field>()
    if (n.name.isNotEmpty()) f += Field(1, n.name.encodeToByteArray())
    f.id(2, n.parent)
    f += uintField(3, n.position, 8)
    return Entry(TYPE_NOTEBOOK, id = n.id, fields = finish(f, n.unknown))
}

fun encodeTag(t: Tag): Entry {
    val f = ArrayList<Field>()
    if (t.name.isNotEmpty()) f += Field(1, t.name.encodeToByteArray())
    return Entry(TYPE_TAG, id = t.id, fields = finish(f, t.unknown))
}

fun encodeLink(l: Link): Entry {
    val f = ArrayList<Field>()
    f.id(1, l.from)
    f.id(2, l.to)
    f += uintField(3, l.type.toLong(), 1)
    if (l.position != 0L) f += uintField(4, l.position, 8)
    if (l.originalDate != 0) f += uintField(5, l.originalDate.toLong(), 4)
    return Entry(TYPE_LINK, id = l.id, fields = finish(f, l.unknown))
}

/** Each decoder returns the record and the number of known fields with a wrong size (dropped). */
fun decodeNotebook(e: Entry): Pair<Notebook, Int> {
    var name = ""
    var parent = RecordId.ZERO
    var position = 0L
    var wrong = 0
    val unknown = ArrayList<Field>()
    for (f in e.fields) when (f.tag) {
        1 -> name = f.value.decodeToString()
        2 -> if (f.value.size == 16) parent = RecordId(f.value) else wrong++
        3 -> if (f.value.size == 8) position = f.value.u64(0) else wrong++
        else -> unknown += f
    }
    return Notebook(e.id, name, parent, position, unknown) to wrong
}

fun decodeTag(e: Entry): Pair<Tag, Int> {
    var name = ""
    val unknown = ArrayList<Field>()
    for (f in e.fields) if (f.tag == 1) name = f.value.decodeToString() else unknown += f
    return Tag(e.id, name, unknown) to 0
}

fun decodeLink(e: Entry): Pair<Link, Int> {
    var l = Link(e.id)
    var wrong = 0
    val unknown = ArrayList<Field>()
    for (f in e.fields) when (f.tag) {
        1 -> if (f.value.size == 16) l = l.copy(from = RecordId(f.value)) else wrong++
        2 -> if (f.value.size == 16) l = l.copy(to = RecordId(f.value)) else wrong++
        3 -> if (f.value.size == 1) l = l.copy(type = f.value.u8(0)) else wrong++
        4 -> if (f.value.size == 8) l = l.copy(position = f.value.u64(0)) else wrong++
        5 -> if (f.value.size == 4) l = l.copy(originalDate = f.value.u32(0).toInt()) else wrong++
        else -> unknown += f
    }
    return l.copy(unknown = unknown) to wrong
}

/** Names compare ignoring ASCII case only (A-Z); other characters must match exactly. */
fun sameNameIgnoringCase(a: String, b: String): Boolean {
    if (a.length != b.length) return false
    for (i in a.indices) {
        val x = a[i]
        val y = b[i]
        if (x == y) continue
        val lx = if (x in 'A'..'Z') x + 32 else x
        val ly = if (y in 'A'..'Z') y + 32 else y
        if (lx != ly) return false
    }
    return true
}

private val ITEM_TEXT_TAGS: Set<Int> = setOf(1, 2, 9, 33, 35, 773, 774, 1024, 1025, 1026, 1027, 1030, 1031, 1032, 1033, 1034, 1037, 1038, 1039, 1040)
private val ITEM_LABELLED_TAGS: Set<Int> = setOf(ItemTag.PHONE, ItemTag.EMAIL)

/**
 * Text is held decoded, which would change bytes that aren't valid UTF-8 on
 * every save (and stamp the field as changed). Where a new text value is just
 * the stored one decoded and encoded again, the stored bytes are kept.
 */
internal fun keepRawText(stored: Entry?, fields: List<Field>, type: Int): List<Field> {
    if (stored == null || stored.flags != 0) return fields
    val text: Set<Int>
    val labelled: Set<Int>
    when (type) {
        TYPE_ITEM -> { text = ITEM_TEXT_TAGS; labelled = ITEM_LABELLED_TAGS }
        TYPE_NOTEBOOK, TYPE_TAG -> { text = setOf(1); labelled = emptySet() }
        else -> return fields
    }
    val old = FieldStamps.valuesByTag(stored.fields)
    val count = HashMap<Int, Int>()
    return fields.map { f ->
        val k = count[f.tag] ?: 0
        count[f.tag] = k + 1
        val before = old[f.tag]?.getOrNull(k)
        val same = before != null && when (f.tag) {
            in text -> before.decodeToString().encodeToByteArray().contentEquals(f.value)
            in labelled -> before.isNotEmpty() && f.value.isNotEmpty() && before[0] == f.value[0] &&
                before.decodeToString(1, before.size).encodeToByteArray().contentEquals(f.value.copyOfRange(1, f.value.size))
            else -> false
        }
        if (same) Field(f.tag, before) else f
    }
}
