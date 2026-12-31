package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import org.crosspda.hub.desktop.ui.components.ChecklistRow
import org.crosspda.hub.desktop.ui.components.PaneGroup
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.width
import androidx.compose.ui.unit.dp
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.Row as ItemRow
import org.crosspda.hub.desktop.SubtaskRow
import org.crosspda.hub.desktop.TagRow
import org.crosspda.hub.desktop.WEEKDAY_SHORT
import org.crosspda.hub.desktop.contactTitle
import org.crosspda.hub.desktop.displayTitle
import org.crosspda.hub.desktop.emailLabel
import org.crosspda.hub.desktop.formatContactDate
import org.crosspda.hub.desktop.formatDate
import org.crosspda.hub.desktop.madeAndChanged
import org.crosspda.hub.desktop.phoneLabel
import org.crosspda.hub.desktop.repeatChoiceOf
import org.crosspda.hub.desktop.repeatWeekdays
import org.crosspda.hub.desktop.roleLabel
import org.crosspda.hub.desktop.ui.components.DetailLine
import org.crosspda.hub.desktop.ui.components.DetailsPane
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role

// The Tasks and Contacts details panes (design D7, D8; mock-up view j): the
// picked item in the dialog's groups, read only, beside the table, with
// Edit... (its dialog) and Hide details at the foot. On by default; Hide
// details, View > Details pane and Ctrl+D turn them off.

/** Lines of the note shown in a pane. */
private const val NOTE_LINES = 4
/** A details line's label ("Tags", "Linked"). */
private const val DETAIL_LABEL_WIDTH = 80f

/** What a pane shows about the picked item, as the model read it. */
class PaneData(
    /** The picked item, or null (the pane then says so). */
    val item: Item?,
    val tags: List<TagRow>,
    val linked: List<LinkedRow>,
    val parent: ItemRow? = null,
    val subtasks: List<SubtaskRow> = emptyList(),
    val nextDue: Int = 0,
    val missedDue: Int = 0,
    val repeats: Boolean = false,
    /** The item's notebook's name ("" for none). */
    val notebook: String = "",
)

/**
 * The picked task: Status, When, Subtasks (a read-only checklist; a click
 * on one opens it), Organise and Note. [onEdit] opens its dialog; reading
 * and opening work while a sync runs, as the dialog opens then too.
 */
@Composable
fun TaskDetailsPane(data: PaneData, onOpen: (RecordId) -> Unit, onHide: () -> Unit, onEdit: () -> Unit = {}) {
    val t = data.item
    val category = categoryOf(data.tags.map { it.name })
    DetailsPane(
        t?.let { displayTitle(it) } ?: "No task picked", "task-details", onHide,
        typeLine = t?.let { listOfNotNull("Task", category).joinToString(" \u00B7 ") },
        onEdit = onEdit, editEnabled = t != null,
    ) {
        if (t == null) return@DetailsPane
        PaneGroup("Status", "task-details-status") {
            if (!data.repeats) DetailLine("Done", if (t.done) "Yes" else "Not yet")
            DetailLine("Priority", t.priority.toString())
        }
        PaneGroup("When", "task-details-when") {
            if (data.repeats) {
                DetailLine("Repeats", repeatText(t.repeatRule, t.dueDate ?: 0))
                if (data.missedDue != 0) DetailLine("Missed", formatDate(data.missedDue))
                DetailLine("Next due", if (data.nextDue != 0) formatDate(data.nextDue) else "No more dates")
            } else {
                DetailLine("Due", t.dueDate?.let { formatDate(it) } ?: "No due date")
            }
        }
        if (data.parent != null || data.subtasks.isNotEmpty()) {
            PaneGroup("Subtasks", "task-details-subtasks") {
                data.parent?.let { p -> Linkish("Subtask of", p.title, "task-details-parent") { onOpen(p.id) } }
                for (s in data.subtasks) {
                    ChecklistRow(s.title, "task-details-subtask-${s.title}", s.done, onCheck = null, onOpen = { onOpen(s.id) }, shownTick = !s.repeats)
                }
                if (data.subtasks.isNotEmpty()) {
                    Label(
                        "${data.subtasks.count { it.done }} of ${data.subtasks.size} done", TextRole.Small, LocalSkin.current.colors.secondary,
                        tag = "task-details-subtasks-done",
                    )
                }
            }
        }
        Common(data, onOpen, "task-details", category)
    }
}

/**
 * The picked contact: its job under the name, then Phone and email,
 * Address, Dates, Organise and Note. [onEdit] opens its dialog.
 */
@Composable
fun ContactDetailsPane(data: PaneData, onOpen: (RecordId) -> Unit, onHide: () -> Unit, onEdit: () -> Unit = {}) {
    val c = data.item
    val job = c?.let { listOf(it.jobTitle, it.company).filter { s -> s.isNotBlank() }.joinToString(", ") }.orEmpty()
    DetailsPane(
        c?.let { contactTitle(it).ifEmpty { displayTitle(it) } } ?: "No contact picked", "contact-details", onHide,
        typeLine = c?.let { listOf("Contact", job).filter { s -> s.isNotEmpty() }.joinToString(" \u00B7 ") },
        onEdit = onEdit, editEnabled = c != null,
    ) {
        if (c == null) return@DetailsPane
        if (c.phones.isNotEmpty() || c.emails.isNotEmpty()) {
            PaneGroup("Phone and email", "contact-details-phones") {
                for (p in c.phones) DetailLine(phoneLabel(p.label), p.text)
                for (e in c.emails) DetailLine(emailLabel(e.label), e.text)
            }
        }
        val address = listOf(c.street, c.city, c.region, c.postcode, c.country).filter { it.isNotBlank() }.joinToString(", ")
        if (address.isNotEmpty()) PaneGroup("Address", "contact-details-address") { DetailLine("Address", address) }
        if (c.birthday != null || c.anniversary != null) {
            PaneGroup("Dates", "contact-details-dates") {
                c.birthday?.let { DetailLine("Birthday", formatContactDate(it)) }
                c.anniversary?.let { DetailLine("Anniversary", formatContactDate(it)) }
            }
        }
        Common(data, onOpen, "contact-details", categoryOf(data.tags.map { it.name }))
    }
}

/** Organise (notebook, tags as chips, linked items), the start of the note, and when it was made and changed. */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun ColumnScope.Common(data: PaneData, onOpen: (RecordId) -> Unit, tag: String, category: String?) {
    val item = data.item ?: return
    val skin = LocalSkin.current
    val c = skin.colors
    PaneGroup("Organise", "$tag-organise") {
        // A task is in no notebook (tasks-without-notebooks D1): no line for it.
        if (!item.has(Role.TASK)) DetailLine("Notebook", data.notebook.ifEmpty { "None" })
        if (data.tags.isNotEmpty()) {
            Row {
                Label("Tags", TextRole.Small, c.secondary, modifier = Modifier.width(DETAIL_LABEL_WIDTH.dp))
                FlowRow(horizontalArrangement = Arrangement.spacedBy(skin.metrics.xsDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
                    for (t in data.tags) Chip(t.name, "$tag-tag-${t.name}", ChipKind.Input, bold = t.name == category)
                }
            }
        }
        for (l in data.linked) Linkish("Linked", "${roleLabel(l.role)} \"${l.title}\"", "$tag-linked-${l.title}") { onOpen(l.id) }
    }
    val note = item.body.lines().filter { it.isNotBlank() }.take(NOTE_LINES).joinToString("\n")
    if (note.isNotEmpty()) PaneGroup("Note", "$tag-note-group") { Label(note, TextRole.Small, c.secondary, tag = "$tag-note") }
    Label(madeAndChanged(item), TextRole.Caption, c.secondary, tag = "$tag-stamps")
}

@Composable
private fun Linkish(label: String, text: String, tag: String, onClick: () -> Unit) {
    val skin = LocalSkin.current
    Row {
        Label(label, TextRole.Small, skin.colors.secondary, modifier = Modifier.width(DETAIL_LABEL_WIDTH.dp))
        Label(text, TextRole.Small, skin.colors.link, modifier = Modifier.clickable(onClick = onClick), tag = tag)
    }
}

/** "Every week", "On Tue, Thu", or the rule as written when it is none of the device's choices. */
fun repeatText(rule: String, start: Int): String = when (val choice = repeatChoiceOf(rule, start)) {
    RepeatChoice.Weekdays -> "On " + WEEKDAY_SHORT.filterIndexed { i, _ -> repeatWeekdays(rule, start) and (1 shl i) != 0 }.joinToString(", ")
    RepeatChoice.Other -> rule
    else -> choice.label
}
