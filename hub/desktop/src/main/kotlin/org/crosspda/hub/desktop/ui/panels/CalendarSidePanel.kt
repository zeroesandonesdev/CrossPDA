package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.described
import org.crosspda.hub.desktop.ui.components.rowLegible
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.unit.Dp
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.ui.unit.dp
import androidx.compose.runtime.CompositionLocalProvider
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.components.Cell
import org.crosspda.hub.desktop.ui.components.LocalListFocus
import org.crosspda.hub.desktop.shortDate
import org.crosspda.hub.desktop.ui.components.DropDown
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import org.crosspda.hub.desktop.CategoryFilter
import org.crosspda.hub.desktop.SideRow
import org.crosspda.hub.desktop.SideTab
import org.crosspda.hub.desktop.ui.components.CheckBox
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.SmallMonth
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import java.time.LocalDate
import java.time.YearMonth

// The Calendar's side panel (design D6): the shown month and the next as
// small months (days with items in bold; a click shows that day), side by
// side when there is room, then the Tasks | Contacts table with a category
// filter and Look up at the bottom. A click selects a row, a double click
// opens it, a task's box ticks it off.

/** What the side panel shows; [categories] are the category names to filter by. */
class CalendarSideData(
    val date: Int,
    val today: Int,
    val marks: Set<Int>,
    val tab: SideTab,
    val category: CategoryFilter,
    val categories: List<String>,
    /** The Look up text the list is filtered by. */
    val query: String,
    val rows: List<SideRow>,
    val selected: RecordId?,
    val canTick: Boolean,
)

class CalendarSideActions(
    val pickDay: (Int) -> Unit,
    /** The small months' arrows: a month back (-1) or on (1). */
    val month: (Int) -> Unit,
    val tab: (SideTab) -> Unit,
    val category: (CategoryFilter) -> Unit,
    val lookUp: (String) -> Unit,
    val select: (SideRow) -> Unit,
    val open: (SideRow) -> Unit,
    val tick: (SideRow) -> Unit,
)

fun categoryLabel(f: CategoryFilter): String = when (f) {
    CategoryFilter.All -> "All categories"
    CategoryFilter.None -> "No category"
    is CategoryFilter.Named -> f.name
}

/**
 * A category filter, tagged [tag]: a dropdown listing ("[tag]-list") All,
 * None and each of [categories] ("[tag]-all", "[tag]-none", "[tag]-<name>");
 * [width] fixes its width (the name cut at the end), else it fits the name.
 */
@Composable
fun CategoryChooser(current: CategoryFilter, categories: List<String>, tag: String, width: Dp = Dp.Unspecified, onPick: (CategoryFilter) -> Unit) {
    val choices = listOf(CategoryFilter.All, CategoryFilter.None) + categories.map { CategoryFilter.Named(it) }
    val tags = choices.map { f ->
        when (f) {
            CategoryFilter.All -> "$tag-all"
            CategoryFilter.None -> "$tag-none"
            is CategoryFilter.Named -> "$tag-${f.name}"
        }
    }
    DropDown(
        choices.map(::categoryLabel), choices.indexOf(current), tag, { onPick(choices[it]) },
        // A filter whose category has gone still names it.
        shown = categoryLabel(current), itemTags = tags, width = width,
    )
}

/** The side panel's width from which the two small months sit side by side (design D19). */
private const val MONTHS_SIDE_BY_SIDE = 380f
/** The category dropdown's width beside Tasks | Contacts. */
private const val SIDE_CATEGORY_WIDTH = 180f
private const val CHECK_COLUMN = 32f
private const val PRIORITY_COLUMN = 32f
private const val DUE_COLUMN = 80f
private const val LOCK_COLUMN = 28f

/** The side table's rows in the order of a header click [sort] ([tab]'s columns), else as listed. */
fun sortedSideRows(rows: List<SideRow>, tab: SideTab, sort: SortState?): List<SideRow> {
    if (sort == null) return rows
    val by: Comparator<SideRow> = when (tab) {
        SideTab.Tasks -> when (sort.column) {
            0 -> compareBy { it.done }
            1 -> compareBy { it.priority }
            3 -> compareBy { it.due }
            else -> compareBy { it.title.lowercase() }
        }
        SideTab.Contacts -> when (sort.column) {
            1 -> compareBy { it.detail.lowercase() }
            else -> compareBy { it.title.lowercase() }
        }
    }
    // Ties keep the listed order (overdue first, then by title).
    return rows.sortedWith(if (sort.ascending) by else by.reversed())
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun CalendarSidePanel(data: CalendarSideData, actions: CalendarSideActions, modifier: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    val today = data.today.takeIf { it != 0 }?.toLocalDate() ?: LocalDate.MIN
    val marked = remember(data.marks) { data.marks.mapTo(HashSet()) { it.toLocalDate() } }
    val shown = data.date.takeIf { it != 0 }?.toLocalDate()
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    BoxWithConstraints(modifier.fillMaxSize().background(c.sidebar).testTag("calendar-side")) {
        val sideBySide = maxWidth >= MONTHS_SIDE_BY_SIDE.dp
        Column(Modifier.fillMaxSize().padding(skin.metrics.mDp), verticalArrangement = gap) {
            if (shown != null) {
                val month = YearMonth.from(shown)
                val first = @Composable {
                    SmallMonth(month, today, shown, marked, "side-month-0", onPick = { actions.pickDay(it.toDateInt()) }, onMonth = actions.month)
                }
                val second = @Composable {
                    SmallMonth(month.plusMonths(1), today, shown, marked, "side-month-1", onPick = { actions.pickDay(it.toDateInt()) })
                }
                if (sideBySide) {
                    Row(Modifier.fillMaxWidth().testTag("side-months"), horizontalArrangement = gap) {
                        Box(Modifier.weight(1f)) { first() }
                        Box(Modifier.weight(1f)) { second() }
                    }
                } else {
                    Column(Modifier.fillMaxWidth().testTag("side-months"), verticalArrangement = gap) {
                        first()
                        second()
                    }
                }
            }
            // Tasks | Contacts, and the category at the right (under it when there's no room).
            FlowRow(
                Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalArrangement = gap,
                itemVerticalAlignment = Alignment.CenterVertically,
            ) {
                Switch(SideTab.entries.map { it.label }, data.tab.ordinal, "side-tab") { actions.tab(SideTab.entries[it]) }
                CategoryChooser(data.category, data.categories, "side-category", SIDE_CATEGORY_WIDTH.dp, actions.category)
            }
            Box(Modifier.weight(1f).fillMaxWidth()) {
                SideTable(data, actions)
                if (data.rows.isEmpty()) {
                    Label(if (data.tab == SideTab.Tasks) "No tasks due" else "No contacts", TextRole.Detail, c.secondary, modifier = Modifier.align(Alignment.Center))
                }
            }
            // Starts from the model's text, so the box and the list agree when the panel comes back.
            var query by remember { mutableStateOf(data.query) }
            TextBox(query, { query = it; actions.lookUp(it) }, "side-lookup", Modifier.fillMaxWidth(), "Look up")
        }
    }
}

/**
 * The Tasks | Contacts table, tagged "side-list": Tasks have done, P, Task
 * and Due (overdue in the today colour), Contacts Name and Primary; both a
 * lock for private items. A header click sorts, a click selects, a double
 * click opens, a task's box ticks it off. Each title is tagged
 * "side-row-<title>", its box "side-row-<title>-check", its lock
 * "side-row-<title>-lock".
 */
@Composable
private fun SideTable(data: CalendarSideData, actions: CalendarSideActions) {
    val skin = LocalSkin.current
    val c = skin.colors
    var sort by remember(data.tab) { mutableStateOf<SortState?>(null) }
    val rows = sortedSideRows(data.rows, data.tab, sort)
    // The side panel's colour as drawn, for the overdue dates on unselected rows.
    val panel = c.sidebar.compositeOver(c.background)
    val lock = TableColumn<SideRow>("", widthDp = LOCK_COLUMN, sortable = false) { row ->
        if (row.locked) SkinIcon(IconId.Private, c.faint, described("Private").testTag("side-row-${row.title}-lock"), sizeDp = skin.type.small)
    }
    val title = @Composable { row: SideRow -> Label(row.title, TextRole.Detail, if (row.done) c.faint else c.text, maxLines = 1, tag = "side-row-${row.title}") }
    val columns = when (data.tab) {
        SideTab.Tasks -> listOf(
            TableColumn<SideRow>("\u2713", widthDp = CHECK_COLUMN) { row ->
                CheckBox(row.done, "side-row-${row.title}-check") { if (data.canTick) actions.tick(row) }
            },
            TableColumn("P", widthDp = PRIORITY_COLUMN) { row -> Cell(row.priority.toString()) },
            TableColumn("Task", weight = 1f) { row -> title(row) },
            TableColumn("Due", widthDp = DUE_COLUMN) { row -> if (row.due != 0) Cell(shortDate(row.due), if (row.overdue) rowLegible(c.today, panel) else null) },
            lock,
        )
        SideTab.Contacts -> listOf(
            TableColumn<SideRow>("Name", weight = 1f) { row -> title(row) },
            TableColumn("Primary", weight = 1f) { row -> Cell(row.detail) },
            lock,
        )
    }
    // Not the frame's list: its keys go to the Calendar's own table on the screens that have one.
    CompositionLocalProvider(LocalListFocus provides null) {
        Table(
            rows = rows,
            key = { it.id },
            columns = columns,
            selection = setOfNotNull(data.selected),
            onSelectionChange = { picked -> picked.lastOrNull()?.let { id -> rows.firstOrNull { it.id == id } }?.let(actions.select) },
            tag = "side-list",
            modifier = Modifier.fillMaxSize(),
            sort = sort,
            onSort = { sort = it },
            onOpen = actions.open,
            jumpText = { it.title },
            muted = { it.done },
            name = data.tab.label,
        )
    }
}
