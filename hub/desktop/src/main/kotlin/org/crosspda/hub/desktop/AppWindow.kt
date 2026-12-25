package org.crosspda.hub.desktop

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.BasicText
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Role

/** The window's colours; [HubTheme] picks light or dark from the system setting. */
data class Palette(
    val background: Color, val sidebar: Color, val selected: Color, val text: Color,
    val secondary: Color, val faint: Color, val divider: Color, val scrim: Color, val link: Color,
)

val LightPalette = Palette(
    background = Color.White, sidebar = Color(0xFFEDEDED), selected = Color(0xFFCCDDEE), text = Color.Black,
    secondary = Color(0xFF444444), faint = Color.Gray, divider = Color.LightGray, scrim = Color(0x88000000),
    link = Color(0xFF1E5AA8),
)

val DarkPalette = Palette(
    background = Color(0xFF1E1E1E), sidebar = Color(0xFF2A2A2A), selected = Color(0xFF34495E), text = Color(0xFFE6E6E6),
    secondary = Color(0xFFBBBBBB), faint = Color(0xFF8A8A8A), divider = Color(0xFF444444), scrim = Color(0xAA000000),
    link = Color(0xFF7FB2F0),
)

val LocalPalette = staticCompositionLocalOf { LightPalette }

/** Follows the system's light or dark setting (owner, 2026-12-25). */
@Composable
fun HubTheme(dark: Boolean = isSystemInDarkTheme(), content: @Composable () -> Unit) =
    CompositionLocalProvider(LocalPalette provides if (dark) DarkPalette else LightPalette, content = content)

/** The main window: sidebar, list pane and editor pane, or the Sync page. */
@Composable
fun HubApp(model: AppModel, syncPage: @Composable () -> Unit) {
    val p = LocalPalette.current
    Row(Modifier.fillMaxSize().background(p.background)) {
        Sidebar(model)
        if (model.section == Section.Sync) {
            Box(Modifier.fillMaxSize().padding(16.dp)) { syncPage() }
        } else {
            ItemList(model, Modifier.width(320.dp).fillMaxHeight())
            Box(Modifier.width(1.dp).fillMaxHeight().background(p.divider))
            Editor(model, Modifier.fillMaxSize())
        }
    }
}

@Composable
private fun Sidebar(model: AppModel) {
    Column(Modifier.width(200.dp).fillMaxHeight().background(LocalPalette.current.sidebar).padding(8.dp).verticalScroll(rememberScrollState())) {
        for (s in Section.entries) {
            Line(s.label, selected = model.section == s && model.notebook == null, bold = true, tag = "section-${s.name}") { model.show(s) }
            val withNotebooks = s == Section.Notes || s == Section.Tasks
            if (withNotebooks && model.section == s) {
                for (nb in model.notebooks) {
                    Line(nb.name, selected = model.notebook == nb.id, indent = 12 + nb.depth * 12, tag = "notebook-${nb.name}") {
                        model.show(s, nb.id)
                    }
                }
                NotebookActions(model)
            }
            if (s == Section.Contacts) Spacer(Modifier.height(12.dp))
        }
        if (model.syncRunning) {
            Spacer(Modifier.height(12.dp))
            Label("Sync running: editing waits", 12, LocalPalette.current.secondary)
        }
        model.readError?.let {
            Spacer(Modifier.height(12.dp))
            Label(it, 12, LocalPalette.current.secondary)
        }
        model.editError?.let {
            Spacer(Modifier.height(12.dp))
            Box(Modifier.testTag("edit-error")) { Label(it, 12, LocalPalette.current.secondary) }
        }
    }
}

@Composable
private fun ItemList(model: AppModel, modifier: Modifier) {
    Column(modifier.padding(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Label(model.section.label, 18, bold = true)
            if (model.section == Section.Notes || model.section == Section.Tasks) {
                ActionButton("+ New", "new-item", model.editable) { model.createItem(model.section.role) }
            }
        }
        Spacer(Modifier.height(6.dp))
        if (model.rows.isEmpty()) Label("Nothing here yet", 13, LocalPalette.current.faint)
        LazyColumn(Modifier.testTag("item-list")) {
            items(model.rows, key = { it.id.toString() }) { row ->
                Column(
                    Modifier.fillMaxWidth().background(if (model.selected?.id == row.id) LocalPalette.current.selected else Color.Transparent)
                        .clickable { model.select(row.id) }.padding(6.dp).testTag("row-${row.title}"),
                ) {
                    Label(row.title, 14)
                    if (row.detail.isNotEmpty()) Label(row.detail, 12, LocalPalette.current.faint)
                }
            }
        }
    }
}

/**
 * Notes and Tasks are edited here (task 9.2), read-only while a sync runs;
 * Calendar and Contacts show a read-only preview until 9.3.
 */
@Composable
private fun Editor(model: AppModel, modifier: Modifier) {
    val item = model.selected
    Column(modifier.padding(16.dp).verticalScroll(rememberScrollState()).testTag("editor")) {
        if (item == null) {
            Label("Select an item", 14, LocalPalette.current.faint)
            return@Column
        }
        if (model.section == Section.Notes || model.section == Section.Tasks) {
            Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                model.editNotice?.let { notice ->
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Box(Modifier.testTag("edit-notice")) { Label(notice, 13, LocalPalette.current.secondary) }
                        ActionButton("OK", "notice-ok") { model.dismissNotice() }
                    }
                }
                TextEditor(model, item)
                OrganiseFields(model, item)
                if (item.has(Role.TASK)) TaskFields(model, item, model.today())
                val others = previewLines(item, "", emptyList()).filter { !it.startsWith("Task") }
                for (line in others) Label(line, 13, LocalPalette.current.secondary)
            }
            return@Column
        }
        SelectionContainer {
            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Label(displayTitle(item), 20, bold = true)
                for (line in previewLines(item, model.selectedNotebook, model.selectedTags.map { it.name })) {
                    Label(line, 13, LocalPalette.current.secondary)
                }
                if (item.body.isNotEmpty()) {
                    Spacer(Modifier.height(8.dp))
                    Label(item.body, 14)
                }
            }
        }
    }
}

private fun previewLines(item: Item, notebook: String, tags: List<String>): List<String> {
    val out = ArrayList<String>()
    if (notebook.isNotEmpty()) out += "Notebook: $notebook"
    if (tags.isNotEmpty()) out += "Tags: " + tags.joinToString(", ")
    if (item.has(Role.TASK)) {
        out += listOfNotNull("Task", item.dueDate?.let { "due ${formatDate(it)}" }, "priority ${item.priority}", if (item.done) "done" else null).joinToString(", ")
    }
    if (item.has(Role.EVENT)) {
        val start = formatDate(item.startDate) + (item.startTime?.let { " " + formatTime(it) } ?: "")
        val end = listOfNotNull(item.endDate?.let { formatDate(it) }, item.endTime?.let { formatTime(it) }).joinToString(" ")
        out += "Event: " + start + (if (end.isNotEmpty()) " to $end" else "") + if (item.allDay) " (all day)" else ""
        if (item.location.isNotBlank()) out += "Location: ${item.location}"
        if (item.repeatRule.isNotBlank()) out += "Repeats: ${item.repeatRule}"
    }
    if (item.has(Role.CONTACT)) {
        if (item.company.isNotBlank() || item.jobTitle.isNotBlank()) out += listOf(item.jobTitle, item.company).filter { it.isNotBlank() }.joinToString(", ")
        for (p in item.phones) out += "Phone: ${p.text}"
        for (e in item.emails) out += "Email: ${e.text}"
        val address = listOf(item.street, item.city, item.region, item.postcode, item.country).filter { it.isNotBlank() }
        if (address.isNotEmpty()) out += "Address: " + address.joinToString(", ")
        item.birthday?.let { out += "Birthday: ${formatDate(it)}" }
        item.anniversary?.let { out += "Anniversary: ${formatDate(it)}" }
    }
    if (item.isPrivate) out += "Private"
    return out
}

@Composable
private fun Line(text: String, selected: Boolean, bold: Boolean = false, indent: Int = 0, tag: String, onClick: () -> Unit) {
    Box(
        Modifier.fillMaxWidth().background(if (selected) LocalPalette.current.selected else Color.Transparent).clickable(onClick = onClick)
            .padding(start = (6 + indent).dp, top = 5.dp, bottom = 5.dp, end = 6.dp).testTag(tag),
    ) {
        Label(text, 14, bold = bold)
    }
}

@Composable
fun Label(s: String, size: Int = 14, color: Color = LocalPalette.current.text, bold: Boolean = false) =
    BasicText(s, style = TextStyle(fontSize = size.sp, color = color, fontWeight = if (bold) FontWeight.SemiBold else FontWeight.Normal))

@Composable
fun Button(label: String, onClick: () -> Unit) {
    Box(Modifier.border(1.dp, LocalPalette.current.secondary).clickable(onClick = onClick).padding(horizontal = 12.dp, vertical = 6.dp)) {
        Label(label)
    }
}
