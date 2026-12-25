package org.crosspda.hub.store

// Items (docs/pim-record-format.md, "0x10 Item"; port of lib/PimStore/src/PimItem.cpp).

object Role {
    const val NOTE = 1
    const val TASK = 2
    const val EVENT = 4
    const val CONTACT = 8
}

object ItemTag {
    const val TITLE = 1
    const val BODY = 2
    const val CREATED = 3
    const val CHANGED = 4
    const val ROLES = 5
    const val NOTEBOOK = 6
    const val PRIVATE = 7
    const val TRASHED_AT = 8
    const val REPEAT_RULE = 9
    const val EXCLUDED_DATE = 10
    const val SOURCE_KIND = 32
    const val SOURCE_FROM = 33
    const val SOURCE_DATE = 34
    const val SOURCE_REFERENCE = 35
    const val NOTE_POSITION = 256
    const val DUE_DATE = 512
    const val PRIORITY = 513
    const val DONE = 514
    const val COMPLETED_AT = 515
    const val FLOATING = 516
    const val LAST_HANDLED = 517
    const val ALL_DAY = 768
    const val START_DATE = 769
    const val START_TIME = 770
    const val END_DATE = 771
    const val END_TIME = 772
    const val TIME_ZONE = 773
    const val LOCATION = 774
    const val ALARM = 775
    const val FIRST_NAME = 1024
    const val LAST_NAME = 1025
    const val COMPANY = 1026
    const val JOB_TITLE = 1027
    const val PHONE = 1028
    const val EMAIL = 1029
    const val STREET = 1030
    const val CITY = 1031
    const val REGION = 1032
    const val POSTCODE = 1033
    const val COUNTRY = 1034
    const val BIRTHDAY = 1035
    const val ANNIVERSARY = 1036
    const val CUSTOM1 = 1037
}

/** Each role's tag range: removing a role removes the whole range, known or not. */
val ROLE_RANGES: List<Triple<Int, Int, Int>> = listOf(
    Triple(Role.NOTE, 256, 511), Triple(Role.TASK, 512, 767), Triple(Role.EVENT, 768, 1023), Triple(Role.CONTACT, 1024, 1279),
)

data class LabelledText(val label: Int, val text: String)

/** One item: a note, task, event and/or contact. Absent optional fields are left out of the record. */
data class Item(
    var id: RecordId = RecordId.ZERO,
    var title: String = "",
    var body: String = "",
    var created: Long = 0,
    var changed: Long = 0,
    var roles: Int = 0,
    var notebook: RecordId = RecordId.ZERO,
    var isPrivate: Boolean = false,
    var trashedAt: Long? = null,
    var repeatRule: String = "",
    var excludedDates: MutableList<Int> = mutableListOf(),
    var sourceKind: Int? = null,
    var sourceFrom: String = "",
    var sourceDate: Long? = null,
    var sourceReference: String = "",
    var notePosition: Long = 0,
    var dueDate: Int? = null,
    var priority: Int = 1,
    var done: Boolean = false,
    var completedAt: Long? = null,
    var floating: Boolean = false,
    var lastHandled: Int? = null,
    var allDay: Boolean = false,
    var startDate: Int = 0,
    var startTime: Int? = null,
    var endDate: Int? = null,
    var endTime: Int? = null,
    var timeZone: String = "",
    var location: String = "",
    var alarms: MutableList<Long> = mutableListOf(),
    var firstName: String = "",
    var lastName: String = "",
    var company: String = "",
    var jobTitle: String = "",
    var phones: MutableList<LabelledText> = mutableListOf(),
    var emails: MutableList<LabelledText> = mutableListOf(),
    var street: String = "",
    var city: String = "",
    var region: String = "",
    var postcode: String = "",
    var country: String = "",
    var birthday: Int? = null,
    var anniversary: Int? = null,
    var custom: MutableList<String> = mutableListOf("", "", "", ""),
    /** Fields this version doesn't know, written back unchanged. */
    var unknown: MutableList<Field> = mutableListOf(),
) {
    fun has(role: Int) = roles and role != 0

    fun deepCopy(): Item = copy(
        excludedDates = excludedDates.toMutableList(), alarms = alarms.toMutableList(), phones = phones.toMutableList(),
        emails = emails.toMutableList(), custom = custom.toMutableList(), unknown = unknown.toMutableList(),
    )
}

enum class ItemError { None, BadPriority, BadDate, EventWithoutStart, EndBeforeStart, RepeatWithoutStart, BadRepeatRule, TooLarge }

private fun clearRoleFields(item: Item, role: Int) {
    when (role) {
        Role.NOTE -> item.notePosition = 0
        Role.TASK -> {
            item.dueDate = null; item.priority = 1; item.done = false
            item.completedAt = null; item.floating = false; item.lastHandled = null
        }
        Role.EVENT -> {
            item.allDay = false; item.startDate = 0; item.startTime = null; item.endDate = null
            item.endTime = null; item.timeZone = ""; item.location = ""; item.alarms = mutableListOf()
        }
        Role.CONTACT -> {
            item.firstName = ""; item.lastName = ""; item.company = ""; item.jobTitle = ""
            item.phones = mutableListOf(); item.emails = mutableListOf(); item.street = ""; item.city = ""
            item.region = ""; item.postcode = ""; item.country = ""; item.birthday = null; item.anniversary = null
            item.custom = mutableListOf("", "", "", "")
        }
    }
    val range = ROLE_RANGES.first { it.first == role }
    item.unknown.removeAll { it.tag in range.second..range.third }
}

fun addRole(item: Item, role: Int) {
    if (item.has(role)) return
    clearRoleFields(item, role)
    item.roles = item.roles or role
}

/** Removes a role and every field in its tag range, known or not. */
fun removeRole(item: Item, role: Int) {
    item.roles = item.roles and role.inv()
    normaliseItem(item)
}

fun normaliseItem(item: Item) {
    for ((role, _, _) in ROLE_RANGES) if (!item.has(role)) clearRoleFields(item, role)
    if (item.allDay) {
        item.startTime = null
        item.endTime = null
    }
    if (!item.has(Role.TASK) && !item.has(Role.EVENT)) {
        item.repeatRule = ""
        item.excludedDates = mutableListOf()
    }
}

fun setDone(item: Item, done: Boolean, now: Long) {
    item.done = done
    item.completedAt = if (done) now else null
}

private fun isLeap(y: Int) = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0

fun isValidDate(yyyymmdd: Int, yearOptional: Boolean = false): Boolean {
    if (yyyymmdd < 0) return false
    val y = yyyymmdd / 10000
    val m = yyyymmdd / 100 % 100
    val d = yyyymmdd % 100
    if (y == 0 && !yearOptional) return false
    if (y > 9999 || m < 1 || m > 12 || d < 1) return false
    val days = intArrayOf(31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31)
    if (d > days[m - 1]) return false
    return !(m == 2 && d == 29 && y != 0 && !isLeap(y))
}

fun validateItem(item: Item): ItemError {
    if (item.excludedDates.any { !isValidDate(it) }) return ItemError.BadDate
    if (item.repeatRule.isNotEmpty()) {
        if (!item.has(Role.EVENT) && !(item.has(Role.TASK) && item.dueDate != null)) return ItemError.RepeatWithoutStart
        if (RepeatRule.parse(item.repeatRule) == null) return ItemError.BadRepeatRule
    }
    if (item.has(Role.TASK)) {
        if (item.priority !in 1..5) return ItemError.BadPriority
        if (item.dueDate?.let { !isValidDate(it) } == true) return ItemError.BadDate
        if (item.lastHandled?.let { !isValidDate(it) } == true) return ItemError.BadDate
    }
    if (item.has(Role.EVENT)) {
        if (item.startDate == 0) return ItemError.EventWithoutStart
        if (!isValidDate(item.startDate)) return ItemError.BadDate
        if (item.endDate?.let { !isValidDate(it) } == true) return ItemError.BadDate
        if (!item.allDay) {
            val start = item.startTime ?: return ItemError.EventWithoutStart
            if (start >= 1440 || (item.endTime ?: 0) >= 1440) return ItemError.BadDate
        }
        val endDate = item.endDate ?: item.startDate
        if (endDate < item.startDate) return ItemError.EndBeforeStart
        if (!item.allDay && endDate == item.startDate && (item.endTime ?: item.startTime!!) < item.startTime!!) {
            return ItemError.EndBeforeStart
        }
    }
    if (item.has(Role.CONTACT)) {
        if (item.birthday?.let { !isValidDate(it, true) } == true) return ItemError.BadDate
        if (item.anniversary?.let { !isValidDate(it, true) } == true) return ItemError.BadDate
    }
    return ItemError.None
}

private class FieldList {
    val fields = ArrayList<Field>()
    fun bytes(tag: Int, b: ByteArray) { fields += Field(tag, b) }
    fun text(tag: Int, s: String) { if (s.isNotEmpty()) bytes(tag, s.encodeToByteArray()) }
    fun uint(tag: Int, v: Long, width: Int) = bytes(tag, uintBytes(v, width))
    fun flag(tag: Int, v: Boolean) { if (v) uint(tag, 1, 1) }
    fun labelled(tag: Int, t: LabelledText) = bytes(tag, byteArrayOf(t.label.toByte()) + t.text.encodeToByteArray())
}

/** The item's fields in tag order (repeated and unknown fields keep their order), without stamps. */
fun encodeItemFields(item: Item): List<Field> {
    val w = FieldList()
    with(ItemTag) {
        w.text(TITLE, item.title)
        w.text(BODY, item.body)
        w.uint(CREATED, item.created, 8)
        w.uint(CHANGED, item.changed, 8)
        if (item.roles != 0) w.uint(ROLES, item.roles.toLong(), 1)
        w.bytes(NOTEBOOK, item.notebook.bytes())
        w.flag(PRIVATE, item.isPrivate)
        item.trashedAt?.let { w.uint(TRASHED_AT, it, 8) }
        if (item.has(Role.TASK) || item.has(Role.EVENT)) {
            w.text(REPEAT_RULE, item.repeatRule)
            for (d in item.excludedDates) w.uint(EXCLUDED_DATE, d.toLong(), 4)
        }
        item.sourceKind?.let { w.uint(SOURCE_KIND, it.toLong(), 1) }
        w.text(SOURCE_FROM, item.sourceFrom)
        item.sourceDate?.let { w.uint(SOURCE_DATE, it, 8) }
        w.text(SOURCE_REFERENCE, item.sourceReference)
        if (item.has(Role.NOTE)) w.uint(NOTE_POSITION, item.notePosition, 8)
        if (item.has(Role.TASK)) {
            item.dueDate?.let { w.uint(DUE_DATE, it.toLong(), 4) }
            if (item.priority != 1) w.uint(PRIORITY, item.priority.toLong(), 1)
            w.flag(DONE, item.done)
            item.completedAt?.let { w.uint(COMPLETED_AT, it, 8) }
            w.flag(FLOATING, item.floating)
            item.lastHandled?.let { w.uint(LAST_HANDLED, it.toLong(), 4) }
        }
        if (item.has(Role.EVENT)) {
            w.flag(ALL_DAY, item.allDay)
            w.uint(START_DATE, item.startDate.toLong(), 4)
            if (!item.allDay) item.startTime?.let { w.uint(START_TIME, it.toLong(), 2) }
            item.endDate?.let { w.uint(END_DATE, it.toLong(), 4) }
            if (!item.allDay) item.endTime?.let { w.uint(END_TIME, it.toLong(), 2) }
            w.text(TIME_ZONE, item.timeZone)
            w.text(LOCATION, item.location)
            for (a in item.alarms) w.uint(ALARM, a, 4)
        }
        if (item.has(Role.CONTACT)) {
            w.text(FIRST_NAME, item.firstName)
            w.text(LAST_NAME, item.lastName)
            w.text(COMPANY, item.company)
            w.text(JOB_TITLE, item.jobTitle)
            for (p in item.phones) w.labelled(PHONE, p)
            for (e in item.emails) w.labelled(EMAIL, e)
            w.text(STREET, item.street)
            w.text(CITY, item.city)
            w.text(REGION, item.region)
            w.text(POSTCODE, item.postcode)
            w.text(COUNTRY, item.country)
            item.birthday?.let { w.uint(BIRTHDAY, it.toLong(), 4) }
            item.anniversary?.let { w.uint(ANNIVERSARY, it.toLong(), 4) }
            for (i in 0 until 4) w.text(CUSTOM1 + i, item.custom[i])
        }
    }
    for (f in item.unknown) w.bytes(f.tag, f.value)
    return w.fields.sortedBy { it.tag } // stable
}

/** Reads an item; returns it with the number of known fields of a wrong size (dropped). */
fun decodeItem(entry: Entry): Pair<Item, Int> {
    val out = Item(id = entry.id)
    var wrongSize = 0
    for (f in entry.fields) {
        val v = f.value
        val len = v.size
        fun text() = v.decodeToString()
        fun fixed(width: Int): Long? = if (len == width) v.uintLe(0, width) else { wrongSize++; null }
        fun labelled(): LabelledText? = if (len < 1) { wrongSize++; null } else LabelledText(v.u8(0), v.decodeToString(1, len))
        with(ItemTag) {
            when (f.tag) {
                TITLE -> out.title = text()
                BODY -> out.body = text()
                CREATED -> fixed(8)?.let { out.created = it }
                CHANGED -> fixed(8)?.let { out.changed = it }
                ROLES -> fixed(1)?.let { out.roles = it.toInt() }
                NOTEBOOK -> if (len == 16) out.notebook = RecordId(v) else wrongSize++
                PRIVATE -> fixed(1)?.let { out.isPrivate = it != 0L }
                TRASHED_AT -> fixed(8)?.let { out.trashedAt = it }
                REPEAT_RULE -> out.repeatRule = text()
                EXCLUDED_DATE -> fixed(4)?.let { out.excludedDates.add(it.toInt()) }
                SOURCE_KIND -> fixed(1)?.let { out.sourceKind = it.toInt() }
                SOURCE_FROM -> out.sourceFrom = text()
                SOURCE_DATE -> fixed(8)?.let { out.sourceDate = it }
                SOURCE_REFERENCE -> out.sourceReference = text()
                NOTE_POSITION -> fixed(8)?.let { out.notePosition = it }
                DUE_DATE -> fixed(4)?.let { out.dueDate = it.toInt() }
                PRIORITY -> fixed(1)?.let { out.priority = it.toInt() }
                DONE -> fixed(1)?.let { out.done = it != 0L }
                COMPLETED_AT -> fixed(8)?.let { out.completedAt = it }
                FLOATING -> fixed(1)?.let { out.floating = it != 0L }
                LAST_HANDLED -> fixed(4)?.let { out.lastHandled = it.toInt() }
                ALL_DAY -> fixed(1)?.let { out.allDay = it != 0L }
                START_DATE -> fixed(4)?.let { out.startDate = it.toInt() }
                START_TIME -> fixed(2)?.let { out.startTime = it.toInt() }
                END_DATE -> fixed(4)?.let { out.endDate = it.toInt() }
                END_TIME -> fixed(2)?.let { out.endTime = it.toInt() }
                TIME_ZONE -> out.timeZone = text()
                LOCATION -> out.location = text()
                ALARM -> fixed(4)?.let { out.alarms.add(it) }
                FIRST_NAME -> out.firstName = text()
                LAST_NAME -> out.lastName = text()
                COMPANY -> out.company = text()
                JOB_TITLE -> out.jobTitle = text()
                PHONE -> labelled()?.let { out.phones.add(it) }
                EMAIL -> labelled()?.let { out.emails.add(it) }
                STREET -> out.street = text()
                CITY -> out.city = text()
                REGION -> out.region = text()
                POSTCODE -> out.postcode = text()
                COUNTRY -> out.country = text()
                BIRTHDAY -> fixed(4)?.let { out.birthday = it.toInt() }
                ANNIVERSARY -> fixed(4)?.let { out.anniversary = it.toInt() }
                in CUSTOM1 until CUSTOM1 + 4 -> out.custom[f.tag - CUSTOM1] = text()
                // The store manages stamps; markers' labels never reach an item.
                TAG_FIELD_STAMPS -> {}
                else -> out.unknown.add(f)
            }
        }
    }
    if (out.priority !in 1..5) out.priority = 1
    return out to wrongSize
}
