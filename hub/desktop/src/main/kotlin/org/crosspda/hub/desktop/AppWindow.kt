package org.crosspda.hub.desktop

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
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
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.AnnotatedString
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
fun HubApp(model: AppModel, files: FileChooser = AwtFileChooser(null), syncPage: @Composable () -> Unit) {
    val p = LocalPalette.current
    // The model's first read, once the window is composed and Compose listens for changes
    // (AppModel doesn't read on creation: a publish before that can be missed for good).
    LaunchedEffect(model) { model.reload() }
    var pinDialog by remember { mutableStateOf<PinDialog?>(null) }
    var restoreStep by remember { mutableStateOf<RestoreStep?>(null) }
    // Hiding private items clears the clipboard if it still holds a private item's text Copy put
    // there (the device clears its clipboard on hide, PimService::setPrivateShown).
    val clipboard = LocalClipboardManager.current
    LaunchedEffect(model.privateShown) {
        if (!model.privateShown) {
            val text = model.takePrivateCopy()
            if (text != null && clipboard.getText()?.text == text) clipboard.setText(AnnotatedString(""))
        }
    }
    Box(Modifier.fillMaxSize()) {
    Row(Modifier.fillMaxSize().background(p.background)) {
        Sidebar(model, files, restoreStep != null, { restoreStep = it }) { pinDialog = it }
        if (model.section == Section.Sync) {
            Box(Modifier.fillMaxSize().padding(16.dp)) { syncPage() }
        } else {
            // The calendar takes the room; its editor keeps a fixed width beside it.
            if (model.section == Section.Calendar) {
                CalendarPane(model, Modifier.weight(1f).fillMaxHeight())
                Box(Modifier.width(1.dp).fillMaxHeight().background(p.divider))
                Editor(model, Modifier.width(460.dp).fillMaxHeight())
            } else {
                ItemList(model, Modifier.width(320.dp).fillMaxHeight())
                Box(Modifier.width(1.dp).fillMaxHeight().background(p.divider))
                Editor(model, Modifier.fillMaxSize())
            }
        }
    }
    pinDialog?.let { d -> PinDialogBox(model, d, switchTo = { pinDialog = it }, close = { pinDialog = null }) }
    restoreStep?.let { st -> RestoreDialogBox(model, files, st, switchTo = { restoreStep = it }, close = { restoreStep = null }) }
    }
}

@Composable
private fun Sidebar(model: AppModel, files: FileChooser, restoreOpen: Boolean, openRestore: (RestoreStep) -> Unit, openPin: (PinDialog) -> Unit) {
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
        Spacer(Modifier.height(12.dp))
        PrivacyRows(model, openPin)
        Spacer(Modifier.height(12.dp))
        BackupRows(model, files, enabled = !restoreOpen, openRestore)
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
            if (model.section == Section.Contacts) ActionButton("+ New", "new-item", model.editable) { model.createContact() }
        }
        Spacer(Modifier.height(6.dp))
        // Read here, not in the list's builder: the worker publishes from its own thread,
        // and a read inside the builder could see two different lists in one measure pass.
        val rows = model.rows
        if (rows.isEmpty()) Label("Nothing here yet", 13, LocalPalette.current.faint)
        LazyColumn(Modifier.testTag("item-list")) {
            items(rows, key = { it.id.toString() }) { row ->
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
 * The selected item's editor, by its roles: the text (title and Markdown
 * body; a contact's name comes from its name fields), then the event, task
 * and contact fields, and the notebook and tags. Read-only while a sync runs.
 * A repeating event opened on one date first asks which dates a change is
 * for, as the device does, with every field read-only until then. "Only
 * this date" sends changes to the date alone: its own copy is made with the
 * first change and then opened. "All dates" edits the series. The choice
 * holds until the user opens something else.
 */
@Composable
private fun Editor(model: AppModel, modifier: Modifier) {
    val item = model.selected
    Column(modifier.padding(16.dp).verticalScroll(rememberScrollState()).testTag("editor")) {
        if (item == null) {
            Label("Select an item", 14, LocalPalette.current.faint)
            return@Column
        }
        val occurrence = model.selectedOccurrence
        val series = item.has(Role.EVENT) && item.repeatRule.isNotEmpty()
        /** The date "Only" was chosen for; -1 for All dates; 0 not chosen yet. */
        var scope by remember(item.id, model.opened) { mutableStateOf(0) }
        val ask = series && occurrence != 0 && scope == 0
        // Only for a date the series no longer gives (a sync moved it): nothing may reach the series.
        val lost = series && scope > 0 && scope != occurrence
        val only = if (series && scope > 0) scope else 0
        val canEdit = !ask && !lost
        Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
            model.parentOffer?.let { parent ->
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Box(Modifier.testTag("parent-offer")) { Label("All subtasks of \"${parent.title}\" are done. Mark it done too?", 13, LocalPalette.current.secondary) }
                    ActionButton("Mark done", "parent-done", model.editable) { model.markParentDone(parent.id) }
                    ActionButton("Leave open", "parent-leave") { model.leaveParentOpen() }
                }
            }
            model.editNotice?.let { notice ->
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Box(Modifier.testTag("edit-notice")) { Label(notice, 13, LocalPalette.current.secondary) }
                    ActionButton("OK", "notice-ok") { model.dismissNotice() }
                }
            }
            if (series && occurrence != 0 || lost) {
                FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    val text = when {
                        lost -> "This date is no longer in the series; open the event again"
                        scope > 0 -> "Changing only ${dayTitle(scope)}"
                        scope < 0 -> "Changing every date"
                        else -> "Repeating event. Change:"
                    }
                    Box(Modifier.testTag("scope-text")) { Label(text, 13, LocalPalette.current.secondary) }
                    if (ask) {
                        ActionButton("Only ${dayTitle(occurrence)}", "scope-only", model.editable) { scope = occurrence }
                        ActionButton("All dates", "scope-all", model.editable) { scope = -1 }
                    }
                }
            }
            // Fields that would change the series itself, not this one date.
            val seriesWide = canEdit && only == 0
            val contactOnly = item.has(Role.CONTACT) && !item.has(Role.NOTE) && !item.has(Role.TASK) && !item.has(Role.EVENT)
            if (contactOnly) ContactFields(model, item, canEdit)
            TextEditor(
                model, item, canEdit, showTitle = !contactOnly,
                bodyLabel = if (contactOnly || item.has(Role.EVENT) && !item.has(Role.NOTE)) "Notes" else "", occurrence = only,
            )
            if (item.has(Role.EVENT)) EventFields(model, item, if (occurrence != 0) occurrence else item.startDate, only, canEdit)
            if (item.has(Role.TASK)) TaskFields(model, item, model.today(), seriesWide)
            if (item.has(Role.CONTACT) && !contactOnly) ContactFields(model, item, seriesWide)
            OrganiseFields(model, item, seriesWide)
            LinksPanel(model, item, seriesWide)
            DetailsPanel(model, item, seriesWide)
        }
    }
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
fun Label(s: String, size: Int = 14, color: Color = LocalPalette.current.text, bold: Boolean = false, tag: String? = null) =
    BasicText(
        s, if (tag != null) Modifier.testTag(tag) else Modifier,
        style = TextStyle(fontSize = size.sp, color = color, fontWeight = if (bold) FontWeight.SemiBold else FontWeight.Normal),
    )

@Composable
fun Button(label: String, onClick: () -> Unit) {
    Box(Modifier.border(1.dp, LocalPalette.current.secondary).clickable(onClick = onClick).padding(horizontal = 12.dp, vertical = 6.dp)) {
        Label(label)
    }
}
