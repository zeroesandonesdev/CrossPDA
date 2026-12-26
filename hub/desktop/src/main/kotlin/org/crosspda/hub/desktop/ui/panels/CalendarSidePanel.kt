package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.CategoryFilter
import org.crosspda.hub.desktop.SideRow
import org.crosspda.hub.desktop.SideTab
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckBox
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.SmallMonth
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.clicks
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import java.time.LocalDate
import java.time.YearMonth

// The Calendar's side panel (design D6): the shown month and the next as
// small months (days with items in bold; a click shows that day), then the
// Tasks | Contacts list with a category filter and Look up. A click selects a
// line, a double click opens it, a task's box ticks it off.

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
 * A category filter, tagged [tag]: a click opens the list ("[tag]-list") of
 * All, None and each of [categories] ("[tag]-all", "[tag]-none", "[tag]-<name>").
 */
@Composable
fun CategoryChooser(current: CategoryFilter, categories: List<String>, tag: String, listModifier: Modifier = Modifier, onPick: (CategoryFilter) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    var choosing by remember { mutableStateOf(false) }
    Column {
        ActionLink(categoryLabel(current) + "  \u25BE", tag, { choosing = !choosing })
        if (choosing) {
            Column(listModifier.border(1.dp, c.divider).background(c.background).testTag("$tag-list")) {
                val choices = listOf(CategoryFilter.All, CategoryFilter.None) + categories.map { CategoryFilter.Named(it) }
                for (f in choices) {
                    val itemTag = when (f) {
                        CategoryFilter.All -> "$tag-all"
                        CategoryFilter.None -> "$tag-none"
                        is CategoryFilter.Named -> "$tag-${f.name}"
                    }
                    Row(
                        Modifier.fillMaxWidth().background(if (f == current) c.selected else Color.Transparent)
                            .clickable { onPick(f); choosing = false }
                            .padding(horizontal = skin.metrics.sDp, vertical = skin.metrics.xsDp).testTag(itemTag),
                    ) {
                        Label(categoryLabel(f), TextRole.Detail)
                    }
                }
            }
        }
    }
}

@Composable
fun CalendarSidePanel(data: CalendarSideData, actions: CalendarSideActions, modifier: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    val today = data.today.takeIf { it != 0 }?.toLocalDate() ?: LocalDate.MIN
    val marked = remember(data.marks) { data.marks.mapTo(HashSet()) { it.toLocalDate() } }
    val shown = data.date.takeIf { it != 0 }?.toLocalDate()
    Column(
        modifier.fillMaxSize().background(c.sidebar).padding(skin.metrics.mDp).testTag("calendar-side"),
        verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        if (shown != null) {
            val month = YearMonth.from(shown)
            SmallMonth(month, today, shown, marked, "side-month-0", onPick = { actions.pickDay(it.toDateInt()) }, onMonth = actions.month)
            SmallMonth(month.plusMonths(1), today, shown, marked, "side-month-1", onPick = { actions.pickDay(it.toDateInt()) })
        }
        Switch(SideTab.entries.map { it.label }, data.tab.ordinal, "side-tab") { actions.tab(SideTab.entries[it]) }
        CategoryChooser(data.category, data.categories, "side-category", Modifier.fillMaxWidth(), actions.category)
        // Starts from the model's text, so the box and the list agree when the panel comes back.
        var query by remember { mutableStateOf(data.query) }
        TextBox(query, { query = it; actions.lookUp(it) }, "side-lookup", Modifier.fillMaxWidth(), "Look up")
        Column(Modifier.weight(1f).fillMaxWidth().verticalScroll(rememberScrollState()).testTag("side-list")) {
            if (data.rows.isEmpty()) {
                Label(if (data.tab == SideTab.Tasks) "No tasks due" else "No contacts", TextRole.Detail, c.faint)
            }
            for (row in data.rows) SideLine(data, actions, row)
        }
    }
}

@Composable
private fun SideLine(data: CalendarSideData, actions: CalendarSideActions, row: SideRow) {
    val skin = LocalSkin.current
    val c = skin.colors
    val tag = "side-row-${row.title}"
    Row(
        Modifier.fillMaxWidth().background(if (row.id == data.selected) c.selected else Color.Transparent)
            .clicks({ actions.select(row) }, { actions.open(row) })
            .padding(horizontal = skin.metrics.xsDp, vertical = skin.metrics.xsDp).testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        if (data.tab == SideTab.Tasks) CheckBox(row.done, "$tag-check") { if (data.canTick) actions.tick(row) }
        Column(Modifier.weight(1f)) {
            Label(row.title, TextRole.Detail, if (row.done) c.faint else c.text, maxLines = 1)
            if (row.detail.isNotEmpty()) Label(row.detail, TextRole.Caption, if (row.overdue) c.today else c.faint, maxLines = 1)
        }
        if (row.locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
    }
}
