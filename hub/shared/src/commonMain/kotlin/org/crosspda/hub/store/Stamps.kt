package org.crosspda.hub.store

// Field stamps, tag 65520 of items and settings records
// (docs/pim-record-format.md, "Field stamps"; hub-sync design D5).

/** The body's stamp: when it last changed, which copy changed it, and what that text was based on. */
data class BodyStamp(val version: Long, val origin: CopyId, val basedOnVersion: Long = 0, val basedOnOrigin: CopyId = CopyId.ZERO)

/**
 * The effective stamps of one entry. [listed] holds the stamps of listed tags
 * (a listed tag with no field means it was removed at that version); every
 * other field is stamped at [base].
 */
data class FieldStamps(
    val stampedFor: Long,
    val base: Long,
    val listed: Map<Int, Long>,
    val body: BodyStamp,
    /** False when the entry had no valid tag 65520 and these are implied. */
    val wasValid: Boolean,
    /** True when the value held a 34-byte body entry (items only). */
    val bodyListed: Boolean = false,
) {
    /** The body rule applies to an item's tag 2 only; in settings tag 2 is a plain field in [listed]. */
    fun stampOf(tag: Int, type: Int): Long = if (type == TYPE_ITEM && tag == ItemTag.BODY) body.version else listed[tag] ?: base

    /** Encodes tag 65520 for an entry of [type] written with [entryOrigin] at [stampedFor]. */
    fun encode(entryOrigin: CopyId, type: Int): Field {
        val w = ByteWriter()
        w.u64(stampedFor)
        w.u64(base)
        val item = type == TYPE_ITEM
        val withBody = item && body != BodyStamp(base, entryOrigin)
        val tags = (listed.keys.filter { !(item && it == ItemTag.BODY) } + if (withBody) listOf(ItemTag.BODY) else emptyList()).sorted()
        for (tag in tags) {
            w.u16(tag)
            if (item && tag == ItemTag.BODY) {
                w.u64(body.version)
                w.bytes(body.origin.bytes())
                w.u64(body.basedOnVersion)
                w.bytes(body.basedOnOrigin.bytes())
            } else {
                w.u64(listed.getValue(tag))
            }
        }
        return Field(TAG_FIELD_STAMPS, w.toByteArray())
    }

    companion object {
        /** A new record, or a restored or re-issued one: every field stamped at [version]. */
        fun fresh(version: Long, origin: CopyId, body: BodyStamp = BodyStamp(version, origin)) =
            FieldStamps(version, version, emptyMap(), body, true)

        /**
         * The stamps of [entry], or the implied ones when they are absent or
         * invalid. The first tag 65520 counts, as in the firmware (PimStamps.cpp readStamps).
         */
        fun of(entry: Entry): FieldStamps {
            val raw = entry.fields.firstOrNull { it.tag == TAG_FIELD_STAMPS }?.value
            return raw?.let { parse(it, entry) } ?: FieldStamps(
                entry.version, entry.version, emptyMap(), BodyStamp(entry.version, entry.origin), false,
            )
        }

        private fun parse(v: ByteArray, entry: Entry): FieldStamps? {
            if (v.size < 16) return null
            val stampedFor = v.u64(0)
            val base = v.u64(8)
            if (stampedFor != entry.version) return null
            val listed = LinkedHashMap<Int, Long>()
            var body = BodyStamp(base, entry.origin)
            var bodyListed = false
            val item = entry.type == TYPE_ITEM
            var pos = 16
            var lastTag = -1
            while (pos < v.size) {
                if (v.size - pos < 10) return null
                val tag = v.u16(pos)
                if (tag <= lastTag) return null
                val isBody = item && tag == ItemTag.BODY
                val need = if (isBody) 34 else 10
                if (v.size - pos < need) return null
                if (isBody) {
                    bodyListed = true
                    body = BodyStamp(v.u64(pos + 2), CopyId.of(v, pos + 10), v.u64(pos + 18), CopyId.of(v, pos + 26))
                } else {
                    listed[tag] = v.u64(pos + 2)
                }
                lastTag = tag
                pos += need
            }
            return FieldStamps(stampedFor, base, listed, body, true, bodyListed)
        }

        /**
         * The writer's rule on every save: fields that changed, appeared or
         * disappeared get [version]; a changed body gets this copy as origin and
         * is based on the previous body stamp unless that was this copy's own.
         * [stored] is the record's winning entry (null for a new record).
         */
        fun forSave(stored: Entry?, newFields: List<Field>, version: Long, thisCopy: CopyId, type: Int): FieldStamps {
            if (stored == null || stored.isDeleted) return fresh(version, thisCopy)
            val item = type == TYPE_ITEM
            val old = of(stored)
            val before = valuesByTag(stored.fields)
            val after = valuesByTag(newFields)
            val listed = HashMap<Int, Long>()
            var body = old.body
            for (tag in (before.keys + after.keys + old.listed.keys)) {
                // Retired item tags leave with their stamps (pim-projects D18).
                if (item && tag in ItemTag.RETIRED) continue
                val changed = !sameValues(before[tag], after[tag])
                if (item && tag == ItemTag.BODY) {
                    if (changed) {
                        body = if (old.body.origin == thisCopy) {
                            BodyStamp(version, thisCopy, old.body.basedOnVersion, old.body.basedOnOrigin)
                        } else {
                            BodyStamp(version, thisCopy, old.body.version, old.body.origin)
                        }
                    }
                    continue
                }
                val stamp = if (changed) version else old.stampOf(tag, type)
                if (stamp != old.base) listed[tag] = stamp
            }
            return FieldStamps(version, old.base, listed, body, true)
        }

        internal fun valuesByTag(fields: List<Field>): Map<Int, List<ByteArray>> {
            val m = LinkedHashMap<Int, MutableList<ByteArray>>()
            for (f in fields) if (f.tag != TAG_FIELD_STAMPS) m.getOrPut(f.tag) { ArrayList() } += f.value
            return m
        }

        internal fun sameValues(a: List<ByteArray>?, b: List<ByteArray>?): Boolean {
            if (a == null || b == null) return a == null && b == null
            return a.size == b.size && a.indices.all { a[it].contentEquals(b[it]) }
        }
    }
}

/**
 * [fields] with tag 65520 replaced, inserted before the first field above it;
 * the other fields keep their order.
 */
fun withStamps(fields: List<Field>, stamps: FieldStamps, origin: CopyId, type: Int): List<Field> {
    val rest = fields.filter { it.tag != TAG_FIELD_STAMPS }
    val at = rest.indexOfFirst { it.tag > TAG_FIELD_STAMPS }.let { if (it < 0) rest.size else it }
    return rest.subList(0, at) + stamps.encode(origin, type) + rest.subList(at, rest.size)
}
