package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.ProjectDraft
import org.crosspda.hub.desktop.ProjectField
import org.crosspda.hub.desktop.formatDate
import org.crosspda.hub.desktop.projectDraftProblem
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.DateField
import org.crosspda.hub.desktop.ui.components.DialogTabs
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.TitleBox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.addDays

// The Project dialog (pim-projects 6.3, D14, D18) on the dialog card: the
// name, then the tabs Project (Dates; Organise with tags and private, no
// notebook), Description and Links. No status and no priority. Save writes
// the draft; Cancel leaves the project as it was; Move to Trash keeps its items.

/**
 * The window over project [base] (its values when the window opened), as
 * the task window: [linked] names its links, [hits] is what the link search
 * found; the window stays until the model closes it.
 */
@Composable
fun ProjectWindow(
    base: ProjectDraft,
    today: Int,
    tagNames: List<String>,
    linked: List<LinkedRow>,
    hits: List<LinkedRow>,
    editable: Boolean,
    saving: Boolean,
    saveProblem: String?,
    onSearch: (String, Int) -> Unit,
    onSave: (ProjectDraft, RecordId?, LinkRequest?) -> Unit,
    onCancel: () -> Unit,
    onOpen: (RecordId) -> Unit,
    onNew: (LinkRequest) -> Unit,
    onDelete: () -> Unit,
) {
    val state = rememberDraft(base, linked)
    val d = state.d
    var page by remember { mutableStateOf(0) }
    val titleFocus = state.focusOf(ProjectField.TITLE)
    val boxes = remember { TypedBoxes() }
    fun ok() {
        if (boxes.tag.isNotBlank()) state.d = state.d.copy(tags = withTag(state.d.tags, boxes.tag))
        boxes.tag = ""
        state.ok(saving, ::projectDraftProblem, onCancel, onOpen, onProblem = { page = 0 }) { onSave(state.d, state.openAfter, state.newAfter) }
    }
    DraftWindow(
        initialFocus = titleFocus,
        title = "Project",
        tag = "project-window",
        noun = "project",
        state = state,
        editable = editable,
        saving = saving,
        saveProblem = saveProblem,
        onOk = { ok() },
        onCancel = onCancel,
        onOpen = onOpen,
        onNew = onNew,
        footerStart = { ActionLink("Move to Trash", "project-window-delete", onDelete, enabled = editable && !saving) },
        typeLine = "Project",
        header = {
            TitleBox(d.title, { state.d = state.d.copy(title = it); state.problem = null }, "project-window-title", "Name", focusRequester = titleFocus)
            FieldProblem(state.problem, ProjectField.TITLE, "project")
        },
        tabs = DialogTabs(
            listOf("Project", "Description", "Links"), page, "project-page-tab",
            badges = listOf(null, if (d.body.isNotBlank()) "" else null, d.links.size.takeIf { it > 0 }?.toString()),
        ) { page = it },
        fillHeight = true,
        scrollBody = page != DESCRIPTION_PAGE,
        typing = boxes.tag.isNotBlank(),
    ) {
        when (page) {
            0 -> ProjectPageTab(d, today, tagNames, state, boxes) {
                state.d = it
                state.problem = null
            }
            DESCRIPTION_PAGE -> TextBox(d.body, { state.d = state.d.copy(body = it) }, "project-body", Modifier.fillMaxWidth().weight(1f), "Description", fillHeight = true)
            else -> LinksEditor(d.links, state.names, hits, onSearch, { state.requestOpen(it, onCancel, onOpen) }, { state.requestNew(it, onCancel, onNew) }) { row, add ->
                state.d = state.d.copy(links = changedLinks(state.d.links, state.names, row, add))
            }
        }
    }
}

/** The Description tab: its box fills the dialog's body. */
private const val DESCRIPTION_PAGE = 1

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun ProjectPageTab(d: ProjectDraft, today: Int, tagNames: List<String>, state: DraftState<ProjectDraft>, boxes: TypedBoxes, change: (ProjectDraft) -> Unit) {
    val skin = LocalSkin.current
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    val problem = state.problem
    FieldGroup("Dates", "project-dates-group") {
        FieldRow("Start", "project-start-row") {
            DateField(
                d.start, { change(d.copy(start = it)) }, "project-start", localDate(today),
                problem = problem?.takeIf { it.field == ProjectField.START }?.text, focusRequester = state.focusOf(ProjectField.START), problemTag = "project-problem",
            )
            FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
                Chip("Today", "project-start-today", enabled = today != 0) { change(d.copy(start = formatDate(today))) }
                Chip("No date", "project-start-none", enabled = d.start.isNotEmpty()) { change(d.copy(start = "")) }
            }
        }
        FieldRow("Target date", "project-target-row") {
            DateField(
                d.target, { change(d.copy(target = it)) }, "project-target", localDate(today),
                problem = problem?.takeIf { it.field == ProjectField.TARGET }?.text, focusRequester = state.focusOf(ProjectField.TARGET), problemTag = "project-problem",
            )
            FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
                Chip("In a week", "project-target-week", enabled = today != 0) { change(d.copy(target = formatDate(addDays(today, 7)))) }
                Chip("No date", "project-target-none", enabled = d.target.isNotEmpty()) { change(d.copy(target = "")) }
            }
        }
    }
    FieldGroup("Organise", "project-organise") {
        FieldRow("Category and tags") { TagChips(d.tags, tagNames, boxes.tag, { boxes.tag = it }) { change(d.copy(tags = it)) } }
        FieldRow("Private") { CheckLine("Private item", d.isPrivate, "private") { change(d.copy(isPrivate = it)) } }
    }
}
