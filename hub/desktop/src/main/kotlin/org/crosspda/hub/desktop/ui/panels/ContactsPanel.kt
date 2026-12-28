package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.LocalFind
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.ui.platform.testTag
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import org.crosspda.hub.desktop.CONTACT_NAME_COLUMN
import org.crosspda.hub.desktop.CategoryFilter
import org.crosspda.hub.desktop.ContactLine
import org.crosspda.hub.desktop.sortContacts
import org.crosspda.hub.desktop.stripPresent
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.NoticeBar
import org.crosspda.hub.desktop.ui.components.AlphabetStrip
import org.crosspda.hub.desktop.ui.components.Cell
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.stripIndex
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId

// The Contacts screen's table (design D8): Name ("Last, First"), Primary
// and Category, sorted by a header click (again: the other way), the
// category filter and Look up, the alphabet strip down the right edge, and
// typing to jump to a name.

private const val LOOKUP_WIDTH = 200f

/** What the table shows: [lines] by name, as the model lists them. */
class ContactsData(
    val lines: List<ContactLine>,
    val category: CategoryFilter,
    val categories: List<String>,
    /** The Look up text the lines were filtered by. */
    val query: String,
    val selection: Set<RecordId>,
    val editable: Boolean,
    val notice: String?,
)

class ContactsActions(
    val select: (Set<RecordId>) -> Unit,
    val open: (RecordId) -> Unit,
    val category: (CategoryFilter) -> Unit,
    val lookUp: (String) -> Unit,
    val newContact: () -> Unit,
    val dismissNotice: () -> Unit,
)

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ContactsPanel(data: ContactsData, actions: ContactsActions, modifier: Modifier = Modifier, filters: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    var sort by remember { mutableStateOf(SortState(CONTACT_NAME_COLUMN)) }
    val rows = sortContacts(data.lines, sort)
    val list = rememberLazyListState()
    val scope = rememberCoroutineScope()
    Column(modifier.fillMaxSize().padding(skin.metrics.mDp), verticalArrangement = gap) {
        // [filters] reports a focused filter box as typing, so the frame's keys leave it alone.
        // Category on the left, Look up at the right (under it when there's no room), as the mock-up.
        FlowRow(
            filters.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalArrangement = gap,
            itemVerticalAlignment = Alignment.CenterVertically,
        ) {
            Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
                Label("Category", TextRole.Detail, c.secondary)
                CategoryChooser(data.category, data.categories, "contact-category", actions.category)
            }
            // Starts from the model's text, so the box and the table agree when the screen comes back.
            var query by remember { mutableStateOf(data.query) }
            TextBox(query, { query = it; actions.lookUp(it) }, "contact-lookup", Modifier.width(LOOKUP_WIDTH.dp), "Look up", selectAllOn = LocalFind.current.asked)
        }
        data.notice?.let { NoticeBar(it, actions.dismissNotice) }
        Row(Modifier.weight(1f)) {
            val columns = listOf(
                TableColumn<ContactLine>("Name", weight = 1.2f) { line -> Label(line.name, TextRole.Detail, maxLines = 1, tag = "row-${line.title}") },
                TableColumn("Primary", weight = 1f) { line -> Cell(line.primary) },
                TableColumn("Category", widthDp = 110f) { line -> Cell(line.category) },
                TableColumn("", widthDp = 28f, sortable = false) { line ->
                    if (line.locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
                },
            )
            Box(Modifier.weight(1f).fillMaxHeight()) {
                Table(
                    rows = rows,
                    key = { it.id },
                    columns = columns,
                    selection = data.selection,
                    onSelectionChange = actions.select,
                    tag = "contacts",
                    modifier = Modifier.fillMaxSize(),
                    sort = sort,
                    onSort = { sort = it },
                    onOpen = { actions.open(it.id) },
                    jumpText = { it.name },
                    state = list,
                )
                // Over the empty table, as the Calendar side panel's.
                if (data.lines.isEmpty()) {
                    Label(
                        if (data.query.isBlank()) "No contacts" else "No contact matches", TextRole.Detail, c.secondary,
                        modifier = Modifier.align(Alignment.Center), tag = "contacts-empty",
                    )
                }
            }
            // Jumps within what the filter and Look up leave, in name order (another sort goes back to it first).
            AlphabetStrip(stripPresent(data.lines), "alpha") { group ->
                val byName = SortState(CONTACT_NAME_COLUMN)
                if (sort != byName) sort = byName
                val named = sortContacts(data.lines, byName)
                val at = stripIndex(named.map { it.sortName }, group)
                if (at >= 0) {
                    actions.select(setOf(named[at].id))
                    scope.launch { list.scrollToItem(at) }
                }
            }
        }
        // New and Edit under the table on the left, as Notes puts New note.
        Row(Modifier.testTag("contact-buttons"), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
            ActionLink("New contact", "contact-new-item", actions.newContact, enabled = data.editable)
            ActionLink("Edit contact", "contact-edit", { data.selection.singleOrNull()?.let(actions.open) }, enabled = data.selection.size == 1)
        }
    }
}
