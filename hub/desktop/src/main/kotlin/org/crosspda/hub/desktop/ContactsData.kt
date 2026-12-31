package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.components.stripLetter
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.LabelledText
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role

// The Contacts table and edit window (design D8): its rows, built on the
// store's worker (hidden private contacts never appear: the store's listing
// skips them), the column sorts, and the window's draft with the rule that
// saves its phones and emails.

/** The device's label order for a new or changed phone (PimRecordContact.cpp kPhoneLabels) and email. */
val PHONE_LABELS = listOf(3, 1, 2, 4, 5, 6, 0)
val EMAIL_LABELS = listOf(0, 1, 2)

fun phoneLabel(label: Int): String = when (label) {
    1 -> "Work phone"
    2 -> "Home phone"
    3 -> "Mobile"
    4 -> "Main phone"
    5 -> "Fax"
    6 -> "Pager"
    0 -> "Phone"
    // A label the device has that the hub doesn't name: as the edit window's dropdown says it.
    else -> "Other"
}

fun emailLabel(label: Int): String = when (label) {
    1 -> "Work email"
    2 -> "Home email"
    0 -> "Email"
    else -> "Other"
}

/** The label as the table's Primary column shows it: "Work", "Mobile". */
fun shortLabel(label: Int, email: Boolean): String = when {
    email -> when (label) {
        1 -> "Work"
        2 -> "Home"
        0 -> "Email"
        else -> "Other"
    }
    else -> when (label) {
        1 -> "Work"
        2 -> "Home"
        3 -> "Mobile"
        4 -> "Main"
        5 -> "Fax"
        6 -> "Pager"
        0 -> "Phone"
        else -> "Other"
    }
}

/** One Contacts table row. */
data class ContactLine(
    val id: RecordId,
    /** "Last, First", one of them, or the company. */
    val name: String,
    /** What the name sorts by: the last name, else the name shown. */
    val sortName: String,
    val firstName: String,
    /** The first phone, else the first email, with its label: "07700 900412 (Mobile)". */
    val primary: String,
    val category: String,
    val locked: Boolean,
    /** The contact's title ("First Last"), as the Agenda, links and the status bar name it. */
    val title: String = name,
)

/** "Last, First", one of them, or the device's title (the company). */
fun contactListName(c: Item): String {
    val first = c.firstName.trim()
    val last = c.lastName.trim()
    return when {
        first.isNotEmpty() && last.isNotEmpty() -> "$last, $first"
        last.isNotEmpty() -> last
        first.isNotEmpty() -> first
        else -> displayTitle(c)
    }
}

fun primaryText(c: Item): String {
    c.phones.firstOrNull()?.let { return "${it.text} (${shortLabel(it.label, false)})" }
    c.emails.firstOrNull()?.let { return "${it.text} (${shortLabel(it.label, true)})" }
    return ""
}

/**
 * Every contact in [category] whose name, company, phone or email holds
 * [query] (case ignored), by name: last name, then first name.
 */
fun contactLines(store: PimStore, category: CategoryFilter, query: String): List<ContactLine> {
    val q = query.trim()
    val wanted = (category as? CategoryFilter.Named)?.let { store.tagNamed(it.name) }
    return store.itemsWithRole(Role.CONTACT).mapNotNull { id ->
        val c = store.item(id) ?: return@mapNotNull null
        val cat = categoryOf(store, id)
        val inCategory = when (category) {
            CategoryFilter.All -> true
            CategoryFilter.None -> cat.isZero
            is CategoryFilter.Named -> wanted != null && cat == wanted
        }
        if (!inCategory) return@mapNotNull null
        val name = contactListName(c)
        if (q.isNotEmpty()) {
            val hay = listOf(name, displayTitle(c), c.company) + c.phones.map { it.text } + c.emails.map { it.text }
            if (hay.none { it.contains(q, ignoreCase = true) }) return@mapNotNull null
        }
        ContactLine(id, name, c.lastName.trim().ifEmpty { name }, c.firstName.trim(), primaryText(c), categoryName(store, id), store.privateItem(c), displayTitle(c))
    }.sortedWith(NAME_ORDER)
}

private val NAME_ORDER = compareBy<ContactLine>({ it.sortName.lowercase() }, { it.firstName.lowercase() }, { it.id })

/** The table's columns: Name, Primary, Category. */
const val CONTACT_NAME_COLUMN = 0

/** [lines] sorted by [sort]'s column (Name sorts by last name); ties by name. An empty cell sorts last either way. */
fun sortContacts(lines: List<ContactLine>, sort: SortState): List<ContactLine> {
    fun text(line: ContactLine) = if (sort.column == 1) line.primary else line.category
    val order = when (sort.column) {
        CONTACT_NAME_COLUMN -> if (sort.ascending) NAME_ORDER else NAME_ORDER.reversed()
        else -> compareBy<ContactLine> { text(it).isEmpty() }.then(
            if (sort.ascending) compareBy { text(it).lowercase() } else compareByDescending { text(it).lowercase() },
        )
    }
    return lines.sortedWith(order.then(NAME_ORDER))
}

/** The letters the alphabet strip has contacts for. */
fun stripPresent(lines: List<ContactLine>): Set<Char> = lines.mapTo(HashSet()) { stripLetter(it.sortName) }

/**
 * One phone or email row in the contact window: [was] is the entry the row
 * started from (null for a row added in the window); [key] keeps the row's
 * identity while rows are added, removed and moved.
 */
data class ContactEntry(val key: Int, val label: Int, val text: String, val was: LabelledText? = null)

/** A contact as its edit window shows it (design D8): only the record format's fields. */
data class ContactDraft(
    val firstName: String,
    val lastName: String,
    val company: String,
    val jobTitle: String,
    val phones: List<ContactEntry>,
    val emails: List<ContactEntry>,
    val street: String,
    val city: String,
    val region: String,
    val postcode: String,
    val country: String,
    /** YYYY-MM-DD, MM-DD for no year, or empty. */
    val birthday: String,
    val anniversary: String,
    val custom: List<String>,
    val body: String,
    val isPrivate: Boolean,
    val tags: List<String>,
    val links: List<RecordId> = emptyList(),
    val notebook: RecordId = RecordId.ZERO,
    /** The projects it is in (pim-projects 6.4). */
    val projects: List<RecordId> = emptyList(),
    /** The names of new projects Save makes for it. */
    val newProjects: List<String> = emptyList(),
)

fun contactDraftOf(c: Item, tags: List<String>, links: List<RecordId>, notebook: RecordId = RecordId.ZERO): ContactDraft {
    var key = 0
    fun rows(list: List<LabelledText>) = list.map { ContactEntry(key++, it.label, it.text, it) }
    return ContactDraft(
        firstName = c.firstName, lastName = c.lastName, company = c.company, jobTitle = c.jobTitle,
        phones = rows(c.phones), emails = rows(c.emails),
        street = c.street, city = c.city, region = c.region, postcode = c.postcode, country = c.country,
        birthday = c.birthday?.let { formatContactDate(it) }.orEmpty(), anniversary = c.anniversary?.let { formatContactDate(it) }.orEmpty(),
        custom = c.custom.toList(), body = c.body, isPrivate = c.isPrivate, tags = tags, links = links, notebook = notebook,
    )
}

/** A one-line draft field and the record field it saves to. */
class DraftField(val field: ContactText, val get: (ContactDraft) -> String)

val CONTACT_NAME_FIELDS = listOf(
    DraftField(ContactText.FirstName) { it.firstName },
    DraftField(ContactText.LastName) { it.lastName },
    DraftField(ContactText.Company) { it.company },
)

val CONTACT_TEXT_FIELDS = listOf(
    DraftField(ContactText.JobTitle) { it.jobTitle },
    DraftField(ContactText.Street) { it.street },
    DraftField(ContactText.City) { it.city },
    DraftField(ContactText.Region) { it.region },
    DraftField(ContactText.Postcode) { it.postcode },
    DraftField(ContactText.Country) { it.country },
    DraftField(ContactText.Custom1) { it.custom[0] },
    DraftField(ContactText.Custom2) { it.custom[1] },
    DraftField(ContactText.Custom3) { it.custom[2] },
    DraftField(ContactText.Custom4) { it.custom[3] },
)

/** The title the draft's names give, as the device's contactTitle. */
fun contactTitleOf(d: ContactDraft): String =
    contactTitle(Item(firstName = d.firstName.trim(), lastName = d.lastName.trim(), company = d.company.trim()))

/**
 * Names a contact made from a typed [name] (every Link, New contact): one
 * word is the first name; with more, the last word is the last name and the
 * rest the first name. The title follows them as the device's contactTitle.
 */
fun nameContact(c: Item, name: String) {
    val words = name.trim().split(Regex("\\s+")).filter { it.isNotEmpty() }
    if (words.size == 1) {
        c.firstName = words[0]
        c.lastName = ""
    } else {
        c.firstName = words.dropLast(1).joinToString(" ")
        c.lastName = words.lastOrNull().orEmpty()
    }
    c.title = contactTitle(c)
}

/** The contact fields a [DraftProblem] names. */
object ContactField {
    /** The names' problem is shown under First name. */
    const val FIRST_NAME = "firstName"
    const val BIRTHDAY = "birthday"
    const val ANNIVERSARY = "anniversary"
}

/**
 * Why [d] can't be saved, or null. [base] tells whether a name was changed;
 * a new contact ([isNew]) always needs one (the model refuses it too).
 */
fun contactDraftProblem(base: ContactDraft, d: ContactDraft, isNew: Boolean = false): DraftProblem? {
    val namesTyped = CONTACT_NAME_FIELDS.any { it.get(d).trim() != it.get(base).trim() }
    if ((namesTyped || isNew) && contactTitleOf(d).isEmpty()) return DraftProblem(ContactField.FIRST_NAME, "A contact needs a name")
    if (d.birthday.isNotBlank() && parseContactDate(d.birthday) == null) {
        return DraftProblem(ContactField.BIRTHDAY, "Type the birthday as YYYY-MM-DD, or MM-DD for no year")
    }
    if (d.anniversary.isNotBlank() && parseContactDate(d.anniversary) == null) {
        return DraftProblem(ContactField.ANNIVERSARY, "Type the anniversary as YYYY-MM-DD, or MM-DD for no year")
    }
    return null
}

/** [rows] with the row [key] moved to the top (the radio: the device treats the first one as primary). */
fun madePrimary(rows: List<ContactEntry>, key: Int): List<ContactEntry> {
    val row = rows.firstOrNull { it.key == key } ?: return rows
    return listOf(row) + rows.filter { it.key != key }
}

class MergeResult(val changed: Boolean, val keptBoth: Boolean)

/**
 * Applies the window's [rows] ([base]: as the window opened) to the store's
 * [current] phones or emails. Each row is matched to the entry it started
 * from as the device's sameEntry does (PimRecordContact.cpp): the same label
 * and text at the same place first, then the same label and text elsewhere,
 * then the same text, never an entry another row already took. So two
 * entries with the same number stay apart. A row cleared or removed takes
 * its entry away (already gone counts as done); a row changed changes its
 * entry in place; if a sync changed or removed that entry meanwhile, the
 * typed entry is added beside it, so both are kept ([MergeResult.keptBoth]),
 * a changed label as well as a changed text. A new row is added at the end;
 * a first row that is not the one the window started with goes to the top.
 * Entries a sync added stay.
 */
fun mergeEntries(current: MutableList<LabelledText>, base: List<ContactEntry>, rows: List<ContactEntry>): MergeResult {
    val before = current.toList()
    val matchOf = HashMap<Int, Int>()
    val claimed = HashSet<Int>()
    val passes = listOf<(LabelledText, Int, Int) -> Boolean>(
        { was, i, j -> j == i && before[j] == was },
        { was, _, j -> before[j] == was },
        { was, i, j -> j == i && before[j].text == was.text },
        { was, _, j -> before[j].text == was.text },
    )
    for (pass in passes) {
        for ((i, b) in base.withIndex()) {
            val was = b.was ?: continue
            if (b.key in matchOf) continue
            val j = before.indices.firstOrNull { it !in claimed && pass(was, i, it) } ?: continue
            matchOf[b.key] = j
            claimed += j
        }
    }
    val drop = HashSet<Int>()
    val replace = HashMap<Int, LabelledText>()
    val added = ArrayList<LabelledText>()
    val finalOf = HashMap<Int, LabelledText>()
    var keptBoth = false
    val rowKeys = rows.mapTo(HashSet()) { it.key }
    for (b in base) if (b.key !in rowKeys) matchOf[b.key]?.let { drop += it }
    fun present(e: LabelledText) = before.indices.any { it !in drop && (replace[it] ?: before[it]) == e } || e in added
    for (row in rows) {
        val clean = row.text.trim()
        val typed = LabelledText(row.label, clean)
        val was = row.was
        val j = matchOf[row.key]
        when {
            was == null -> if (clean.isNotEmpty()) {
                if (!present(typed)) added += typed
                finalOf[row.key] = typed
            }
            clean.isEmpty() -> j?.let { drop += it }
            clean == was.text && row.label == was.label -> j?.let { finalOf[row.key] = before[it] }
            j != null && before[j] == was -> {
                // The same entry twice is one: a change onto another's text takes this one away.
                if (present(typed)) drop += j else replace[j] = typed
                finalOf[row.key] = typed
            }
            // A sync changed or removed it: the typed entry is kept beside the sync's.
            else -> {
                if (!present(typed)) {
                    added += typed
                    keptBoth = true
                }
                finalOf[row.key] = typed
            }
        }
    }
    val out = ArrayList<LabelledText>()
    for (j in before.indices) if (j !in drop) out += replace[j] ?: before[j]
    out += added
    val first = rows.firstOrNull { it.text.isNotBlank() }
    if (first != null && first.key != base.firstOrNull()?.key) {
        val at = finalOf[first.key]?.let { e -> out.indexOfFirst { it == e } } ?: -1
        if (at > 0) out.add(0, out.removeAt(at))
    }
    current.clear()
    current.addAll(out)
    return MergeResult(current != before, keptBoth)
}
