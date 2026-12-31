package org.crosspda.hub.store

// Items (docs/pim-record-format.md, "0x10 Item"; port of lib/PimStore/src/PimItem.cpp).

object Role {
    const val NOTE = 1
    const val TASK = 2
    const val EVENT = 4
    const val CONTACT = 8
    /** A project (pim-projects design D1). */
    const val PROJECT = 16
    /** An attachment of a note (design D6). */
    const val FILE = 32
}

/** Roles that take an item out of every notebook (pim-projects D4, D6). */
const val NO_NOTEBOOK_ROLES = Role.PROJECT or Role.FILE

/** Roles that put an item in a notebook (tasks-without-notebooks D1), unless it has a [NO_NOTEBOOK_ROLES] role. */
const val NOTEBOOK_ROLES = Role.NOTE or Role.CONTACT

/**
 * Whether an item with [roles] is in a notebook (docs/pim-record-format.md,
 * "Which items are in a notebook"; tasks-without-notebooks D1; device
 * `inNotebook` in PimItem.h): never with the project or file role; then a
 * note or contact is, and an event is unless it is also a task. Tasks and
 * items with no known role are not, whatever their tag 6 holds.
 */
fun inNotebook(roles: Int): Boolean =
    roles and NO_NOTEBOOK_ROLES == 0 && (roles and NOTEBOOK_ROLES != 0 || roles and (Role.EVENT or Role.TASK) == Role.EVENT)

/** Writers zero tag 6 of a task, project or file in no notebook; an item with no known role keeps its stored tag 6 (never edited). */
fun dropsNotebook(roles: Int): Boolean = roles and (Role.TASK or NO_NOTEBOOK_ROLES) != 0 && !inNotebook(roles)

/** A task with the note or contact role: refused on save ([ItemError.TaskMixed]) and split by [PimStore.tidyTasks]. */
fun taskMixed(roles: Int): Boolean = roles and Role.TASK != 0 && roles and NOTEBOOK_ROLES != 0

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
    const val PROJECT_START = 1282
    const val PROJECT_TARGET = 1283
    const val FILE_NAME = 1536
    const val FILE_SIZE = 1537
    const val FILE_HASH = 1538
    const val FILE_MEDIA_TYPE = 1539
    const val FILE_ADDED_ON = 1540

    /**
     * Retired project tags (status, priority, finished at; pim-projects D18):
     * never written, and dropped with their stamps when read.
     */
    val RETIRED: Set<Int> = setOf(1280, 1281, 1284)
}

/** Each role's tag range: removing a role removes the whole range, known or not. */
val ROLE_RANGES: List<Triple<Int, Int, Int>> = listOf(
    Triple(Role.NOTE, 256, 511), Triple(Role.TASK, 512, 767), Triple(Role.EVENT, 768, 1023), Triple(Role.CONTACT, 1024, 1279),
    Triple(Role.PROJECT, 1280, 1535), Triple(Role.FILE, 1536, 1791),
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
    /** A project's start and target dates (YYYYMMDD); the target is not before the start. */
    var projectStart: Int? = null,
    var projectTarget: Int? = null,
    /**
     * Fields this version doesn't know, written back unchanged. A file item's
     * fields (1536-1540) are kept here too, as the device keeps them: they are
     * written once and never changed ([fileInfo], [fileFields]).
     */
    var unknown: MutableList<Field> = mutableListOf(),
) {
    fun has(role: Int) = roles and role != 0

    fun deepCopy(): Item = copy(
        excludedDates = excludedDates.toMutableList(), alarms = alarms.toMutableList(), phones = phones.toMutableList(),
        emails = emails.toMutableList(), custom = custom.toMutableList(), unknown = unknown.toMutableList(),
    )
}

enum class ItemError {
    None, BadPriority, BadDate, EventWithoutStart, EndBeforeStart, RepeatWithoutStart, BadRepeatRule, TooLarge,
    /** A project's target date before its start date. */
    TargetBeforeStart,
    /** A file item's fields (1536-1540) or its file role changed (pim-projects D6). */
    FileChanged,
    /** A task with the note or contact role (tasks-without-notebooks D2). */
    TaskMixed,
}

/** A file item's fields (docs/pim-record-format.md, "File role"). */
data class FileInfo(val name: String, val size: Long, val sha256: ByteArray, val mediaType: String, val addedOn: String) {
    override fun equals(other: Any?) = other is FileInfo && name == other.name && size == other.size &&
        sha256.contentEquals(other.sha256) && mediaType == other.mediaType && addedOn == other.addedOn
    override fun hashCode() = name.hashCode() * 31 + sha256.contentHashCode()
}

/** The item's file fields, or null if it isn't a file or they can't be read (a missing name, size or hash). */
fun fileInfo(item: Item): FileInfo? {
    if (!item.has(Role.FILE)) return null
    fun last(tag: Int) = item.unknown.lastOrNull { it.tag == tag }?.value
    val name = last(ItemTag.FILE_NAME)?.decodeToString() ?: return null
    val size = last(ItemTag.FILE_SIZE)?.takeIf { it.size == 8 }?.uintLe(0, 8) ?: return null
    val hash = last(ItemTag.FILE_HASH)?.takeIf { it.size == 32 } ?: return null
    return FileInfo(name, size, hash.copyOf(), last(ItemTag.FILE_MEDIA_TYPE)?.decodeToString() ?: "", last(ItemTag.FILE_ADDED_ON)?.decodeToString() ?: "")
}

/** The raw fields for [info], to put in a new file item's [Item.unknown]; an empty media type is left out. */
fun fileFields(info: FileInfo): List<Field> = buildList {
    add(Field(ItemTag.FILE_NAME, info.name.encodeToByteArray()))
    add(Field(ItemTag.FILE_SIZE, uintBytes(info.size, 8)))
    add(Field(ItemTag.FILE_HASH, info.sha256.copyOf()))
    if (info.mediaType.isNotEmpty()) add(Field(ItemTag.FILE_MEDIA_TYPE, info.mediaType.encodeToByteArray()))
    add(Field(ItemTag.FILE_ADDED_ON, info.addedOn.encodeToByteArray()))
}

private fun isFileField(f: Field) = f.tag in ItemTag.FILE_NAME..ItemTag.FILE_ADDED_ON

/** Both have the file role or neither, with the same file fields in the same order (device `sameFileFields`). */
internal fun sameFileFields(a: Item, b: Item): Boolean {
    if (a.has(Role.FILE) != b.has(Role.FILE)) return false
    val x = a.unknown.filter(::isFileField)
    val y = b.unknown.filter(::isFileField)
    return x.size == y.size && x.indices.all { x[it].tag == y[it].tag && x[it].value.contentEquals(y[it].value) }
}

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
        Role.PROJECT -> {
            item.projectStart = null; item.projectTarget = null
        }
        // A file's fields are raw ones, cleared with the range below.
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
    // Written as all-zero for a task, project or file.
    if (dropsNotebook(item.roles)) item.notebook = RecordId.ZERO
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
    if (taskMixed(item.roles)) return ItemError.TaskMixed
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
    if (item.has(Role.PROJECT)) {
        if (item.projectStart?.let { !isValidDate(it) } == true || item.projectTarget?.let { !isValidDate(it) } == true) return ItemError.BadDate
        val start = item.projectStart
        val target = item.projectTarget
        if (start != null && target != null && target < start) return ItemError.TargetBeforeStart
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
        if (item.has(Role.PROJECT)) {
            item.projectStart?.let { w.uint(PROJECT_START, it.toLong(), 4) }
            item.projectTarget?.let { w.uint(PROJECT_TARGET, it.toLong(), 4) }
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
                PROJECT_START -> fixed(4)?.let { out.projectStart = it.toInt() }
                PROJECT_TARGET -> fixed(4)?.let { out.projectTarget = it.toInt() }
                // Retired project tags: dropped (D18), so a save never writes them again.
                in RETIRED -> {}
                // The store manages stamps; markers' labels never reach an item.
                TAG_FIELD_STAMPS -> {}
                else -> out.unknown.add(f)
            }
        }
    }
    if (out.priority !in 1..5) out.priority = 1
    return out to wrongSize
}
