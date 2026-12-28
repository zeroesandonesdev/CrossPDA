package org.crosspda.hub.desktop

import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role

// The Calendar's side list (design D6): Tasks due on the shown day and
// overdue ones, or every contact, each filtered by category and Look up.
// Built on the store's worker; private items hidden by the PIN never appear
// (the store's listing skips them).

/** The side list's tabs. */
enum class SideTab(val label: String) { Tasks("Tasks"), Contacts("Contacts") }

/**
 * The category filter: [All], items with [None], or one category by [name]
 * (an item's category is its first tag by name, as on the device).
 */
sealed interface CategoryFilter {
    data object All : CategoryFilter
    data object None : CategoryFilter
    data class Named(val name: String) : CategoryFilter
}

/** One line of the side list. */
data class SideRow(
    val id: RecordId,
    val title: String,
    /** Task: when it was due if overdue; contact: the first phone, else the first email. */
    val detail: String,
    val done: Boolean = false,
    val locked: Boolean = false,
    /** Task: due before today and not done. */
    val overdue: Boolean = false,
    /** Task: it repeats (ticking it handles the date due, as on the device). */
    val repeating: Boolean = false,
    /** Task: its priority, 1-5. */
    val priority: Int = 0,
    /** Task: the date it is listed for (YYYYMMDD; the missed date when overdue). */
    val due: Int = 0,
)

private fun passes(store: PimStore, id: RecordId, title: String, category: CategoryFilter, query: String): Boolean {
    if (query.isNotBlank() && !title.contains(query.trim(), ignoreCase = true)) return false
    return when (category) {
        CategoryFilter.All -> true
        CategoryFilter.None -> categoryOf(store, id).isZero
        is CategoryFilter.Named -> store.tagNamed(category.name)?.let { it == categoryOf(store, id) } == true
    }
}

/**
 * Tasks for the side list: overdue ones first (oldest due first; a repeating
 * task by its missed date), then those due on [date] by title. A task is
 * listed once.
 */
fun sideTasks(store: PimStore, date: Int, today: Int, category: CategoryFilter, query: String, title: (RecordId) -> String): List<SideRow> {
    if (date == 0) return emptyList()
    val overdue = ArrayList<Pair<Int, SideRow>>()
    store.forEachItem { t ->
        if (!t.has(Role.TASK)) return@forEachItem
        val repeating = t.repeatRule.isNotEmpty()
        val due = if (repeating) store.taskDue(t.id, today).missed else (t.dueDate ?: 0).takeIf { !t.done } ?: 0
        if (due == 0 || due >= today) return@forEachItem
        val name = title(t.id)
        if (!passes(store, t.id, name, category, query)) return@forEachItem
        overdue += due to SideRow(t.id, name, "Due ${shortDate(due)}", locked = store.privateItem(t), overdue = true, repeating = repeating, priority = t.priority, due = due)
    }
    val listed = overdue.mapTo(HashSet()) { it.second.id }
    val onDay = store.tasksDueBetween(date, date, today).filter { it.date == date && it.task !in listed }.mapNotNull { d ->
        val t = store.item(d.task) ?: return@mapNotNull null
        val name = title(t.id)
        if (!passes(store, t.id, name, category, query)) return@mapNotNull null
        SideRow(t.id, name, "", done = t.done && !d.repeating, locked = store.privateItem(t), repeating = d.repeating, priority = t.priority, due = date)
    }.distinctBy { it.id }
    return overdue.sortedWith(compareBy({ it.first }, { it.second.title.lowercase() })).map { it.second } +
        onDay.sortedWith(compareBy({ it.title.lowercase() }, { it.id }))
}

/** Every contact matching [category] and [query], by name. */
fun sideContacts(store: PimStore, category: CategoryFilter, query: String, title: (RecordId) -> String): List<SideRow> =
    store.itemsWithRole(Role.CONTACT).mapNotNull { id ->
        val c = store.item(id) ?: return@mapNotNull null
        val name = title(id)
        if (!passes(store, id, name, category, query)) return@mapNotNull null
        SideRow(id, name, (c.phones.firstOrNull() ?: c.emails.firstOrNull())?.text.orEmpty(), locked = store.privateItem(c))
    }.sortedWith(compareBy({ it.title.lowercase() }, { it.id }))
