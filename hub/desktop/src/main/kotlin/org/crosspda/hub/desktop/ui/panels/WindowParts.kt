package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.SnapshotStateMap
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.DAY_START_MINUTES
import org.crosspda.hub.desktop.DraftProblem
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.NotebookRow
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.formatTime
import org.crosspda.hub.desktop.nameBefore
import org.crosspda.hub.desktop.parseTime
import org.crosspda.hub.desktop.roleLabel
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import org.crosspda.hub.desktop.ui.components.DialogTabs
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.EditWindow
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MenuButton
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.ProblemText
import org.crosspda.hub.desktop.ui.components.RemoveMark
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role

// What the event, task and contact windows share (design D10): the draft
// and its OK, the question before opening a linked item with changes typed,
// the save's state lines, and the tags and links editors. Tags and links are
// part of the draft: saved on OK, gone on Cancel.

/** Width and most height of a window's page. */
const val EDIT_PAGE_WIDTH = 440f
const val EDIT_PAGE_HEIGHT = 400f
const val EDIT_DATE_WIDTH = 110f

/** The repeat choices offered as buttons (On days has its own row; Other is only shown). */
val REPEAT_CHOICES = listOf(
    RepeatChoice.None, RepeatChoice.Daily, RepeatChoice.Weekly, RepeatChoice.Fortnightly, RepeatChoice.Monthly, RepeatChoice.Yearly,
)

/** The link search's tabs: what can be linked. */
private val LINK_TABS = listOf(Role.NOTE to "Notes", Role.TASK to "Tasks", Role.EVENT to "Events", Role.CONTACT to "Contacts")

/**
 * A window's draft over [base] (the item as the window opened; [isNew]: an
 * item not yet in the store, made by OK). [openAsk] is a linked item asked
 * about because changes are typed; [openAfter] the item to open once the
 * draft is saved. [newAsk] and [newAfter] are the same for Link, New.
 */
@Stable
class DraftState<D>(val base: D, linked: List<LinkedRow>, val isNew: Boolean = false) {
    var d by mutableStateOf(base)
    /** Why the last Save stopped, shown under its field; cleared by the next change. */
    var problem by mutableStateOf<DraftProblem?>(null)
    /** Counts Saves stopped by a problem: each one puts the focus in the problem's field again. */
    var problemShown by mutableStateOf(0)
    private val fieldFocus = HashMap<String, FocusRequester>()
    var openAsk by mutableStateOf<RecordId?>(null)
    var openAfter by mutableStateOf<RecordId?>(null)
    var newAsk by mutableStateOf<LinkRequest?>(null)
    var newAfter by mutableStateOf<LinkRequest?>(null)
    /** Names of the items in the draft's links, and of those linked in the window. */
    val names: SnapshotStateMap<RecordId, LinkedRow> = mutableStateMapOf<RecordId, LinkedRow>().apply { linked.forEach { put(it.id, it) } }
    val dirty: Boolean get() = d != base

    /** The requester for [field]'s box: the window puts the focus there when a problem names it. */
    fun focusOf(field: String): FocusRequester = fieldFocus.getOrPut(field) { FocusRequester() }

    /** True when the problem shown is about [field]. */
    fun problemAt(field: String): Boolean = problem?.field == field

    /**
     * Save: a problem [problemOf] finds in the draft stops it (kept, its tab
     * shown by [onProblem], the focus put in its field); nothing changed
     * closes the window (opening [openAfter]); otherwise [save].
     */
    fun ok(
        saving: Boolean, problemOf: (D) -> DraftProblem?, onCancel: () -> Unit, onOpen: (RecordId) -> Unit,
        onProblem: (DraftProblem) -> Unit = {}, save: () -> Unit,
    ) {
        if (saving) return
        val found = problemOf(d)
        problem = found
        when {
            found != null -> {
                onProblem(found)
                problemShown++
                openAfter = null
                newAfter = null
            }
            // A new item is made by OK even unchanged (it may start with a title).
            d == base && !isNew && newAfter == null -> {
                onCancel()
                openAfter?.let(onOpen)
            }
            else -> save()
        }
    }

    /**
     * Link, New: with nothing typed the item is made, linked and opened at
     * once ([onNew]); otherwise Save / Discard / Keep editing is asked. A new
     * item's window always saves first: there is nothing to link to before.
     */
    fun requestNew(r: LinkRequest, onCancel: () -> Unit, onNew: (LinkRequest) -> Unit) {
        if (d == base && !isNew) {
            onCancel()
            onNew(r)
        } else {
            newAsk = r
        }
    }

    /** A linked item clicked: opened at once if nothing is typed, else asked about. */
    fun requestOpen(id: RecordId, onCancel: () -> Unit, onOpen: (RecordId) -> Unit) {
        if (d == base) {
            onCancel()
            onOpen(id)
        } else {
            openAsk = id
        }
    }
}

/** [problem]'s text under its field when it is about [field], tagged "[noun]-problem", [indent] in (past the field's label). */
@Composable
fun FieldProblem(problem: DraftProblem?, field: String, noun: String, indent: Dp = 0.dp) {
    if (problem?.field == field) ProblemText(problem.text, "$noun-problem", Modifier.padding(start = indent))
}

@Composable
fun <D> rememberDraft(base: D, linked: List<LinkedRow>, isNew: Boolean = false): DraftState<D> = remember { DraftState(base, linked, isNew) }

/**
 * An item window tagged [tag] over [state]. Its message bars: Save /
 * Discard / Keep editing before opening a linked item ("open-ask"), why the
 * last Save saved nothing ("[noun]-problem"), Saving… ("[noun]-saving") and
 * the sync note. Its body: [top] (the title and any question of the
 * window's own), then [content]. Save waits while a question is open or a
 * save is on its way; Cancel and close wait for the save. A refused save
 * opens nothing later.
 */
@Composable
fun <D> DraftWindow(
    title: String,
    tag: String,
    noun: String,
    state: DraftState<D>,
    editable: Boolean,
    saving: Boolean,
    saveProblem: String?,
    onOk: () -> Unit,
    onCancel: () -> Unit,
    onOpen: (RecordId) -> Unit,
    okEnabled: Boolean = true,
    /** The window's title box: it has the focus first. */
    initialFocus: FocusRequester? = null,
    onNew: (LinkRequest) -> Unit = {},
    footerStart: @Composable RowScope.() -> Unit = {},
    top: @Composable ColumnScope.() -> Unit = {},
    /** As [EditWindow]'s: the type line and header (a title box), the tabs, and the body's height. */
    typeLine: String? = null,
    header: (@Composable ColumnScope.() -> Unit)? = null,
    tabs: DialogTabs? = null,
    fillHeight: Boolean = false,
    scrollBody: Boolean = true,
    /** Something typed but not yet in the draft (a box's text Save adds): Esc and close ask first, as for a change. */
    typing: Boolean = false,
    /** The window's own question, a message bar shown above the others. */
    question: @Composable ColumnScope.() -> Unit = {},
    content: @Composable ColumnScope.() -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    // A Save stopped by a problem: the focus goes to its field once its tab is shown.
    LaunchedEffect(state.problemShown) {
        val field = state.problem?.field ?: return@LaunchedEffect
        withFrameNanos { }
        runCatching { state.focusOf(field).requestFocus() }
    }
    LaunchedEffect(saveProblem) {
        if (saveProblem != null) {
            state.openAfter = null
            state.newAfter = null
        }
    }
    EditWindow(
        title = title,
        dirty = state.dirty || typing,
        tag = tag,
        onOk = onOk,
        onCancel = onCancel,
        okEnabled = okEnabled && !saving && state.openAsk == null && state.newAsk == null,
        cancelEnabled = !saving,
        initialFocus = initialFocus,
        // Save in the question with a problem: its field keeps the focus, not the title.
        focusFirst = { state.problem?.let { state.focusOf(it.field) } },
        footerStart = footerStart,
        typeLine = typeLine,
        header = header,
        tabs = tabs,
        fillHeight = fillHeight,
        scrollBody = scrollBody,
        message = {
            question()
            state.openAsk?.let { id ->
                MessageBar("Save your changes to this $noun before opening ${state.names[id]?.title.orEmpty()}?", "open-ask", MessageKind.Question) {
                    ActionLink("Save", "open-ask-save", { state.openAsk = null; state.openAfter = id; onOk() }, primary = true)
                    ActionLink("Discard", "open-ask-discard", { state.openAsk = null; onCancel(); onOpen(id) })
                    ActionLink("Keep editing", "open-ask-keep", { state.openAsk = null })
                }
            }
            state.newAsk?.let { r ->
                val what = "a new ${roleLabel(r.role).lowercase()}"
                MessageBar(
                    if (state.isNew) "Save this $noun before making $what linked to it?" else "Save your changes to this $noun before making $what?",
                    "open-ask", MessageKind.Question,
                ) {
                    ActionLink("Save", "open-ask-save", { state.newAsk = null; state.newAfter = r; onOk() }, primary = true)
                    // A new item discarded has nothing to link to.
                    if (!state.isNew) ActionLink("Discard", "open-ask-discard", { state.newAsk = null; onCancel(); onNew(r) })
                    ActionLink("Keep editing", "open-ask-keep", { state.newAsk = null })
                }
            }
            // A draft's problem is shown under its field; this is a save the model refused.
            if (state.problem == null) saveProblem?.let { MessageBar(it, "$noun-problem", MessageKind.Problem) }
            if (saving) MessageBar("Saving\u2026", "$noun-saving")
            if (!editable) MessageBar("A sync is running: Save waits for it to end.", "$noun-sync")
        },
    ) {
        top()
        content()
    }
}

/**
 * The links in a draft ([links]): each opens with a click and goes with
 * Remove; Link existing searches for more ([onSearch]: text and role;
 * [hits]: what it found). Nothing is saved before OK. New note, task or
 * event ([new]) asks for a title (and an event's start, today) and is
 * made in the item's notebook, linked and opened, as the device's Link, New.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun LinksEditor(
    links: List<RecordId>, names: Map<RecordId, LinkedRow>, hits: List<LinkedRow>, onSearch: (String, Int) -> Unit,
    open: (RecordId) -> Unit, new: (LinkRequest) -> Unit, change: (LinkedRow, Boolean) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    FieldGroup("Linked", "links-group") {
        if (links.isEmpty()) Label("Nothing linked", TextRole.Small, c.secondary, tag = "links-none")
        for (id in links) {
            val row = names[id] ?: continue
            // The kind, the title (a click opens it) and the remove mark, as one line.
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
                Label(roleLabel(row.role), TextRole.Small, c.secondary, modifier = Modifier.width(56.dp))
                Label(row.title, TextRole.Detail, c.link, maxLines = 1, modifier = Modifier.weight(1f).clickable { open(id) }, tag = "linked-${row.title}")
                RemoveMark("the link to ${row.title}", "link-remove-${row.title}") { change(row, false) }
            }
        }
    }
    var searching by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    var role by remember { mutableStateOf(Role.NOTE) }
    var newRole by remember { mutableStateOf(0) }
    val newRoles = listOf(Role.NOTE, Role.TASK, Role.EVENT)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        ActionLink("Link existing\u2026", "link-existing", {
            searching = !searching
            newRole = 0
            if (searching) onSearch(query, role)
        })
        // New note, task or event: a menu, as the device's Link, New.
        MenuButton("New", "link-new", newRoles.map { "New ${roleLabel(it).lowercase()}" }, newRoles.map { "link-new-${roleLabel(it)}" }) { i ->
            newRole = newRoles[i]
            searching = false
        }
    }
    if (newRole != 0) {
        var title by remember(newRole) { mutableStateOf("") }
        var start by remember(newRole) { mutableStateOf(formatTime(DAY_START_MINUTES)) }
        var badStart by remember(newRole) { mutableStateOf(false) }
        val make = {
            val at = if (newRole == Role.EVENT) parseTime(start) else DAY_START_MINUTES
            if (at == null) {
                badStart = true
            } else if (title.isNotBlank()) {
                new(LinkRequest(newRole, title.trim(), at))
                newRole = 0
            }
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
            TextBox(title, { title = it }, "link-new-title", Modifier.width(220.dp), "Title of the new ${roleLabel(newRole).lowercase()}", onSubmit = make)
            if (newRole == Role.EVENT) TextBox(start, { start = it; badStart = false }, "link-new-start", Modifier.width(EDIT_DATE_WIDTH.dp), "Starts at HH:MM", onSubmit = make)
            ActionLink("Create", "link-new-ok", make, enabled = title.isNotBlank(), primary = true)
            ActionLink("Cancel", "link-new-cancel", { newRole = 0 })
        }
        if (badStart) Label("Type the start as HH:MM", TextRole.Small, c.today)
    }
    if (searching) {
        TextBox(query, { query = it; onSearch(it, role) }, "link-search", Modifier.width(EDIT_PAGE_WIDTH.dp), "Search")
        FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
            for ((r, label) in LINK_TABS) ActionLink(label, "link-tab-$label", { role = r; onSearch(query, r) }, primary = role == r)
        }
        val shown = hits.filter { it.id !in links }
        if (shown.isEmpty()) Label(if (query.isBlank()) "Nothing to link" else "Nothing found", TextRole.Small, c.faint)
        for (hit in shown) {
            Label(hit.title, TextRole.Detail, modifier = Modifier.clickable { change(hit, true) }, tag = "hit-${hit.title}")
        }
    }
}

/** [names] after linking or unlinking [row]: the new list of links in a draft. */
fun changedLinks(links: List<RecordId>, names: MutableMap<RecordId, LinkedRow>, row: LinkedRow, add: Boolean): List<RecordId> {
    if (add) names[row.id] = row
    return if (add) links + row.id else links - row.id
}

/**
 * The tags in a draft ([tags]): each goes with its ✕; a name typed is added
 * (Enter or Add), with names already in use ([tagNames]) offered as it is typed.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun TagsEditor(tags: List<String>, tagNames: List<String>, change: (List<String>) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    Label("Category and tags", TextRole.Detail, bold = true)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        if (tags.isEmpty()) Label("No tags", TextRole.Small, c.faint)
        for (t in tags) ActionLink("$t  \u2715", "tag-remove-$t", { change(tags - t) })
    }
    var typed by remember { mutableStateOf("") }
    val add = {
        val name = typed.trim()
        if (name.isNotEmpty() && tags.none { it.equals(name, ignoreCase = true) }) change(tags + name)
        typed = ""
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        TextBox(typed, { typed = it }, "tag-input", Modifier.width(200.dp), "New tag", onSubmit = add)
        ActionLink("Add", "tag-add", add, enabled = typed.isNotBlank())
    }
    val suggestions = if (typed.isBlank()) emptyList() else tagNames.filter { n ->
        n.startsWith(typed.trim(), ignoreCase = true) && tags.none { it.equals(n, ignoreCase = true) }
    }.take(6)
    if (suggestions.isNotEmpty()) {
        FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
            for (n in suggestions) ActionLink(n, "tag-suggest-$n", { change(tags + n); typed = "" })
        }
    }
}

/**
 * The draft's notebook ([notebook]; ZERO: the store's default), changed
 * from the list of [notebooks]; saved on OK, as the device's Move.
 */
@Composable
fun NotebookField(notebook: RecordId, notebooks: List<NotebookRow>, change: (RecordId) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    var picking by remember { mutableStateOf(false) }
    val name = notebooks.firstOrNull { it.id == notebook }?.name ?: notebooks.firstOrNull()?.name ?: "(none)"
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        Label("Notebook", TextRole.Detail, c.secondary)
        ActionLink("$name  \u25BE", "notebook-field", { picking = !picking })
    }
    if (picking) {
        Column {
            for (nb in notebooks) {
                Label(
                    nb.name, TextRole.Detail, if (nb.id == notebook) c.link else c.text,
                    modifier = Modifier.clickable { change(nb.id); picking = false }.padding(start = (4 + nb.depth * 12).dp, top = 2.dp, bottom = 2.dp),
                    tag = "notebook-pick-${nb.name}",
                )
            }
        }
    }
}

/**
 * The draft's notebook ([notebook]; ZERO: the store's default, the first)
 * as a dropdown tagged "notebook-field" of [notebooks], indented by depth,
 * rows tagged "notebook-pick-<name>"; saved on Save, as the device's Move.
 */
@Composable
fun NotebookDropDown(notebook: RecordId, notebooks: List<NotebookRow>, change: (RecordId) -> Unit) {
    val at = notebooks.indexOfFirst { it.id == notebook }.coerceAtLeast(0)
    DropDown(
        notebooks.map { it.name }, at, "notebook-field", { change(notebooks[it].id) },
        enabled = notebooks.isNotEmpty(), shown = if (notebooks.isEmpty()) "(none)" else null,
        indents = notebooks.map { it.depth }, itemTags = notebooks.map { "notebook-pick-${it.name}" },
    )
}

/** The category among [tags]: the first by the device's and the Agenda's `nameBefore` (UTF-8 bytes, ASCII case folded). */
fun categoryOf(tags: List<String>): String? = tags.minWithOrNull(::nameBefore)

/** [tags] with [name] (trimmed) added, unless it is blank or there already, ignoring case. */
fun withTag(tags: List<String>, name: String): List<String> {
    val clean = name.trim()
    return if (clean.isEmpty() || tags.any { it.equals(clean, ignoreCase = true) }) tags else tags + clean
}

/**
 * The draft's [tags] as chips with a remove mark ("tag-remove-<name>"), the
 * category (the first by the device's `nameBefore`) in bold, then a small
 * box ("tag-input", [typed]) whose text is added by Enter or by leaving
 * the box (the window's Save adds what is left in it), offering the names
 * in use ([tagNames]) as chips while typing ("tag-suggest-<name>").
 * Nothing is saved before Save.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun TagChips(tags: List<String>, tagNames: List<String>, typed: String, onTyped: (String) -> Unit, change: (List<String>) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    val category = categoryOf(tags)
    val add = {
        val next = withTag(tags, typed)
        if (next != tags) change(next)
        onTyped("")
    }
    var hadFocus by remember { mutableStateOf(false) }
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap, itemVerticalAlignment = Alignment.CenterVertically) {
        for (t in tags) {
            Chip(t, "tag-$t", ChipKind.Input, bold = t == category, onRemove = { change(tags - t) }, removeTag = "tag-remove-$t")
        }
        TextBox(
            typed, onTyped, "tag-input",
            Modifier.width(TAG_INPUT_WIDTH.dp).onFocusChanged {
                if (hadFocus && !it.hasFocus && typed.isNotBlank()) add()
                hadFocus = it.hasFocus
            },
            "+ Tag", onSubmit = add,
        )
    }
    val suggestions = if (typed.isBlank()) emptyList() else tagNames.filter { n ->
        n.startsWith(typed.trim(), ignoreCase = true) && tags.none { it.equals(n, ignoreCase = true) }
    }.take(6)
    if (suggestions.isNotEmpty()) {
        FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
            for (n in suggestions) Chip(n, "tag-suggest-$n", ChipKind.Add) { change(tags + n); onTyped("") }
        }
    }
    Label("The first tag A-Z is the category", TextRole.Small, c.secondary)
}

/** The tag box's width beside the chips. */
private const val TAG_INPUT_WIDTH = 120f
