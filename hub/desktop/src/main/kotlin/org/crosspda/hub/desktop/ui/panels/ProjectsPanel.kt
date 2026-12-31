package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.ContextMenuArea
import androidx.compose.foundation.ContextMenuItem
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.Role as UiRole
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.DAY_START_MINUTES
import org.crosspda.hub.desktop.MemberLine
import org.crosspda.hub.desktop.ProjectLine
import org.crosspda.hub.desktop.ProjectPage
import org.crosspda.hub.desktop.ProjectSection
import org.crosspda.hub.desktop.TaskLine
import org.crosspda.hub.desktop.formatTime
import org.crosspda.hub.desktop.parseTime
import org.crosspda.hub.desktop.projectDateText
import org.crosspda.hub.desktop.roleLabel
import org.crosspda.hub.desktop.shortDate
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckBox
import org.crosspda.hub.desktop.ui.components.LINE_WIDTH
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.LocalFind
import org.crosspda.hub.desktop.ui.components.MenuButton
import org.crosspda.hub.desktop.ui.components.ScrollPane
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.rowLegible
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.components.Cell
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.focusOutline
import org.crosspda.hub.desktop.ui.components.rowSurface
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role

// The Projects screen (pim-projects D14, D18): the project list on the left
// with Look up and New project, and the project page on the right as one
// list: the header (name, dates, Link), the description, then the Tasks,
// Events, Notes and Contacts sections, each row with its type mark and a
// dividing line. No tabs, no status or priority, no Show filter.

class ProjectListData(
    val lines: List<ProjectLine>,
    val selected: RecordId?,
    val query: String,
    val editable: Boolean,
    /** Counts the asks to name a new project (New in the toolbar): each one opens the name box. */
    val newAsked: Int = 0,
    /** The last [newAsked] that opened the box. */
    val newHandled: Int = 0,
)

class ProjectListActions(
    val select: (RecordId) -> Unit,
    val lookUp: (String) -> Unit,
    val newProject: (String) -> Unit,
    val newHandled: (Int) -> Unit = {},
)

/** The Target column's width. */
private const val TARGET_WIDTH = 104f

/** The box for a new project's or a new member's title. */
private const val NEW_TITLE_WIDTH = 220f

@Composable
fun ProjectListPanel(data: ProjectListData, actions: ProjectListActions, modifier: Modifier = Modifier, filters: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    var naming by remember { mutableStateOf(false) }
    // Only a New pressed since the last one handled opens the box (not coming back to the screen).
    LaunchedEffect(data.newAsked) {
        if (data.newAsked > data.newHandled) {
            naming = true
            actions.newHandled(data.newAsked)
        }
    }
    Column(modifier.fillMaxSize().padding(skin.metrics.mDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        Row(filters.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            // Starts from the model's text, so the box and the list agree when the screen comes back, and
            // follows it when the model changes it (opening a project the Look up hides clears it). What was
            // typed and not yet published back is waited for, so a late echo doesn't undo typing.
            var query by remember { mutableStateOf(data.query) }
            val sent = remember { ArrayDeque<String>() }
            LaunchedEffect(data.query) {
                val at = sent.indexOf(data.query)
                if (at >= 0) repeat(at + 1) { sent.removeFirst() } else if (data.query != query) {
                    sent.clear()
                    query = data.query
                }
            }
            TextBox(query, { query = it; sent.addLast(it); actions.lookUp(it) }, "project-lookup", Modifier.weight(1f), "Look up projects", selectAllOn = LocalFind.current.asked)
        }
        val columns = listOf(
            TableColumn<ProjectLine>("Project", weight = 1f, sortable = false) { line ->
                Label(line.title, TextRole.Detail, c.text, maxLines = 1, tag = "project-row-${line.title}")
            },
            TableColumn("Target", widthDp = TARGET_WIDTH, sortable = false) { line -> Cell(line.targetText.removePrefix("Target: ")) },
        )
        Table(
            rows = data.lines,
            key = { it.id },
            columns = columns,
            selection = setOfNotNull(data.selected),
            onSelectionChange = { sel -> sel.lastOrNull()?.let(actions.select) },
            tag = "project-list",
            modifier = Modifier.weight(1f).fillMaxWidth(),
            jumpText = { it.title },
            name = "Projects",
        )
        if (naming) {
            NewTitleRow("new-project", "Name of the new project", data.editable, onCancel = { naming = false }) { title ->
                actions.newProject(title)
                naming = false
            }
        } else {
            ActionLink("New project", "new-project", { naming = true }, enabled = data.editable)
        }
        if (data.lines.isEmpty()) Label(if (data.query.isBlank()) "No projects yet" else "No project matches", TextRole.Detail, c.faint, tag = "projects-none")
    }
}

/** A title box with Create and Cancel, focused when it opens; Enter creates. Tagged "[tag]-title", "-ok" and "-cancel". */
@Composable
private fun NewTitleRow(tag: String, placeholder: String, editable: Boolean, onCancel: () -> Unit, onMake: (String) -> Unit) {
    val skin = LocalSkin.current
    var title by remember { mutableStateOf("") }
    val make = { if (title.isNotBlank()) onMake(title.trim()) }
    val focus = remember { FocusRequester() }
    LaunchedEffect(Unit) { focus.requestFocus() }
    // The box over its buttons: the list column is too narrow for all three in a row.
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
        TextBox(title, { title = it }, "$tag-title", Modifier.fillMaxWidth(), placeholder, enabled = editable, onSubmit = make, focusRequester = focus)
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            ActionLink("Create", "$tag-ok", make, enabled = editable && title.isNotBlank(), primary = true)
            ActionLink("Cancel", "$tag-cancel", onCancel)
        }
    }
}

class ProjectPageData(
    val page: ProjectPage?,
    /** Any project to show: false says how to make one. */
    val anyProjects: Boolean,
    val editable: Boolean,
)

class ProjectPageActions(
    /** A member row clicked: a task, event or contact opens in its window over the page; a note in Notes. */
    val open: (RecordId) -> Unit,
    /** A task row's box: a repeating row ticks its own date. */
    val tick: (TaskLine) -> Unit,
    val remove: (RecordId) -> Unit,
    /** Link, New: the kind, its title and (an event) its start today. */
    val linkNew: (role: Int, title: String, start: Int) -> Unit,
    /** Link, Existing: the hub's link search opens under the header. */
    val linkExisting: () -> Unit,
    /** Edit...: the Project dialog (6.3). */
    val edit: () -> Unit = {},
)

/** Link's New kinds, in the device's order (D18). */
private val NEW_ROLES = listOf(Role.NOTE, Role.TASK, Role.EVENT, Role.CONTACT)

/**
 * The project page. [notices] (the parent offer, an edit's notice) and
 * [linkSearch] (the link search, when open) go under the header.
 */
@Composable
fun ProjectPagePanel(
    data: ProjectPageData, actions: ProjectPageActions, modifier: Modifier = Modifier,
    notices: @Composable ColumnScope.() -> Unit = {}, linkSearch: @Composable ColumnScope.() -> Unit = {},
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val page = data.page
    Column(modifier.fillMaxSize().padding(skin.metrics.lDp).testTag("project-page"), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        if (page == null) {
            Label(if (data.anyProjects) "Select a project" else "No projects yet: use New project to make one", TextRole.Body, c.faint, tag = "project-none")
            return@Column
        }
        var newRole by remember(page.id) { mutableStateOf(0) }
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.Top, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    SkinIcon(IconId.Project, c.secondary)
                    Label(page.title, TextRole.Title, bold = true, maxLines = 2, tag = "project-title")
                    if (page.locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
                }
                Label("Start: ${projectDateText(page.start)}  \u00B7  Target: ${projectDateText(page.target)}", TextRole.Detail, c.secondary, tag = "project-dates")
            }
            val linkItems = NEW_ROLES.map { "New ${roleLabel(it).lowercase()}" } + "Existing\u2026"
            val linkTags = NEW_ROLES.map { "project-new-${roleLabel(it)}" } + "project-link-existing"
            MenuButton("Link", "project-link", linkItems, linkTags, enabled = data.editable) { i ->
                if (i < NEW_ROLES.size) {
                    newRole = NEW_ROLES[i]
                } else {
                    newRole = 0
                    actions.linkExisting()
                }
            }
            ActionLink("Edit\u2026", "project-edit", actions.edit)
        }
        if (page.description.isNotBlank()) Label(page.description, TextRole.Detail, c.text, maxLines = DESCRIPTION_LINES, tag = "project-description")
        if (newRole != 0) NewMemberRow(newRole, data.editable, { newRole = 0 }) { title, start ->
            actions.linkNew(newRole, title, start)
            newRole = 0
        }
        notices()
        linkSearch()
        ScrollPane(Modifier.weight(1f).fillMaxWidth().testTag("project-sections")) {
            if (page.empty) {
                Label("Nothing in this project yet", TextRole.Body, c.secondary, tag = "project-empty")
                Label("Use Link to add a new or existing note, task, event or contact", TextRole.Detail, c.secondary, tag = "project-empty-hint")
                return@ScrollPane
            }
            for (section in ProjectSection.entries) {
                val count = page.rows(section)
                if (count == 0) continue
                SectionHeading(section, count)
                when (section) {
                    ProjectSection.Tasks -> for (line in page.tasks) TaskRow(line, line.id in page.members, data.editable, actions)
                    ProjectSection.Events -> for (line in page.events) MemberRow(line, data.editable, actions)
                    ProjectSection.Notes -> for (line in page.notes) MemberRow(line, data.editable, actions)
                    ProjectSection.Contacts -> for (line in page.contacts) MemberRow(line, data.editable, actions)
                }
            }
        }
    }
}

/** The description's lines before it is cut with "...". */
private const val DESCRIPTION_LINES = 6

/** Link, New's title box (and an event's start, today at it); Enter or Create makes it. */
@Composable
private fun NewMemberRow(role: Int, editable: Boolean, onCancel: () -> Unit, onMake: (String, Int) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    var title by remember(role) { mutableStateOf("") }
    var start by remember(role) { mutableStateOf(formatTime(DAY_START_MINUTES)) }
    var badStart by remember(role) { mutableStateOf(false) }
    val make = {
        val at = if (role == Role.EVENT) parseTime(start) else DAY_START_MINUTES
        if (at == null) badStart = true else if (title.isNotBlank()) onMake(title.trim(), at)
    }
    val what = roleLabel(role).lowercase()
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        TextBox(title, { title = it }, "project-new-title", Modifier.width(NEW_TITLE_WIDTH.dp), if (role == Role.CONTACT) "Name of the new contact" else "Title of the new $what", enabled = editable, onSubmit = make)
        if (role == Role.EVENT) {
            Label("Today at", TextRole.Detail, c.secondary)
            TextBox(start, { start = it; badStart = false }, "project-new-start", Modifier.width(EDIT_DATE_WIDTH.dp), "HH:MM", enabled = editable, onSubmit = make)
        }
        ActionLink("Create", "project-new-ok", make, enabled = editable && title.isNotBlank(), primary = true)
        ActionLink("Cancel", "project-new-cancel", onCancel)
    }
    if (badStart) Label("Type the start as HH:MM", TextRole.Small, c.secondary, tag = "project-new-bad")
}

/** A section's heading: its type icon, its name and its count, such as "Tasks (6)". */
@Composable
private fun SectionHeading(section: ProjectSection, count: Int) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(
        Modifier.fillMaxWidth().padding(top = skin.metrics.mDp, bottom = skin.metrics.xsDp).semantics { heading() },
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        SkinIcon(sectionIcon(section.role), c.secondary)
        Label("${section.label} ($count)", TextRole.Heading, bold = true, tag = "project-section-${section.name}")
    }
    RowLine()
}

/** The thin line under each heading and row, so each item is clearly marked and separated (D18). */
@Composable
private fun RowLine() {
    Box(Modifier.fillMaxWidth().height(LINE_WIDTH.dp).background(LocalSkin.current.colors.divider))
}

/** The type icon of a section and its rows. */
private fun sectionIcon(role: Int): IconId = when (role) {
    Role.TASK -> IconId.Task
    Role.EVENT -> IconId.Event
    Role.CONTACT -> IconId.Contact
    else -> IconId.Note
}

/**
 * A row: [mark] (the type icon, or a task's tick box), the title, the
 * detail at the right and the private lock; a click opens the item, and a
 * right click offers Open and, for a member, Remove from project.
 */
@Composable
private fun RowFrame(
    id: RecordId, title: String, tag: String, member: Boolean, editable: Boolean, locked: Boolean, actions: ProjectPageActions,
    indent: Int = 0, spokenDetail: String = "", detail: @Composable () -> Unit = {}, mark: @Composable () -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val menu = {
        listOfNotNull(
            ContextMenuItem("Open") { actions.open(id) },
            ContextMenuItem("Remove from project") { actions.remove(id) }.takeIf { member && editable },
        )
    }
    ContextMenuArea(items = menu) {
        Row(
            Modifier.fillMaxWidth().then(rowSurface(false)).focusOutline()
                .clickable(role = UiRole.Button, onClickLabel = "Open") { actions.open(id) }
                // Its name to screen readers: the title, the detail shown, and "private" for the lock.
                .semantics { contentDescription = listOf(title, spokenDetail, if (locked) "private" else "").filter { it.isNotEmpty() }.joinToString(", ") }
                .padding(vertical = skin.metrics.sDp, horizontal = skin.metrics.xsDp).testTag(tag),
            verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
        ) {
            if (indent > 0) Spacer(Modifier.width(skin.metrics.lDp * indent))
            mark()
            Label(title, TextRole.Detail, c.text, maxLines = 1, modifier = Modifier.weight(1f))
            detail()
            if (locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
        }
    }
    RowLine()
}

@Composable
private fun MemberRow(line: MemberLine, editable: Boolean, actions: ProjectPageActions) {
    val c = LocalSkin.current.colors
    RowFrame(
        line.id, line.title, "member-${line.title}", member = true, editable = editable, locked = line.locked, actions = actions,
        spokenDetail = line.detail, detail = { if (line.detail.isNotEmpty()) Label(line.detail, TextRole.Small, c.secondary, maxLines = 1) },
    ) {
        SkinIcon(sectionIcon(line.role), c.secondary)
    }
}

/** A task row: its tick box is its mark (D18), ticking in place; subtasks nest under their task. */
@Composable
private fun TaskRow(line: TaskLine, member: Boolean, editable: Boolean, actions: ProjectPageActions) {
    val skin = LocalSkin.current
    val c = skin.colors
    val tag = "member-${line.title}" + if (line.missed) "-missed" else ""
    val due = if (line.due == 0) "" else if (line.missed) "Missed ${shortDate(line.due)}" else shortDate(line.due)
    RowFrame(
        line.id, line.title, tag, member = member, editable = editable, locked = line.locked, actions = actions, indent = line.depth,
        spokenDetail = listOf("priority ${line.priority}", due).filter { it.isNotEmpty() }.joinToString(", "),
        detail = {
            if (line.due != 0) {
                Label(due, TextRole.Small, if (line.missed) rowLegible(c.today, c.background) else c.secondary, maxLines = 1)
            }
        },
    ) {
        CheckBox(line.done, tag.replaceFirst("member-", "member-check-"), name = "Done: ${line.title}") {
            if (editable && line.tickable) actions.tick(line)
        }
        Label("P${line.priority}", TextRole.Small, c.secondary, maxLines = 1)
    }
}
