package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.clickable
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

// The Tasks and Contacts details panes (design D7, D8): the picked item's
// dates, repeat, tags, linked items and the start of its note, beside the
// table. On by default; Hide details (and View > Details pane) turns them off.

/** Lines of the note shown in a pane. */
private const val NOTE_LINES = 4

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
)

@Composable
fun TaskDetailsPane(data: PaneData, onOpen: (RecordId) -> Unit, onHide: () -> Unit) {
    val t = data.item
    DetailsPane(t?.let { displayTitle(it) } ?: "No task picked", "task-details", onHide) {
        if (t == null) return@DetailsPane
        if (data.repeats) {
            DetailLine("Repeats", repeatText(t.repeatRule, t.dueDate ?: 0))
            if (data.missedDue != 0) DetailLine("Missed", formatDate(data.missedDue))
            DetailLine("Next due", if (data.nextDue != 0) formatDate(data.nextDue) else "No more dates")
        } else {
            DetailLine("Due", t.dueDate?.let { formatDate(it) } ?: "No due date")
            DetailLine("Done", if (t.done) "Yes" else "No")
        }
        DetailLine("Priority", t.priority.toString())
        data.parent?.let { p -> Linkish("Subtask of", p.title, "task-details-parent") { onOpen(p.id) } }
        if (data.subtasks.isNotEmpty()) DetailLine("Subtasks", "${data.subtasks.count { it.done }} of ${data.subtasks.size} done")
        Common(data, onOpen, "task-details")
    }
}

@Composable
fun ContactDetailsPane(data: PaneData, onOpen: (RecordId) -> Unit, onHide: () -> Unit) {
    val c = data.item
    DetailsPane(c?.let { contactTitle(it).ifEmpty { displayTitle(it) } } ?: "No contact picked", "contact-details", onHide) {
        if (c == null) return@DetailsPane
        val job = listOf(c.jobTitle, c.company).filter { it.isNotBlank() }.joinToString(", ")
        if (job.isNotEmpty()) Label(job, TextRole.Small, LocalSkin.current.colors.secondary)
        for (p in c.phones) DetailLine(phoneLabel(p.label), p.text)
        for (e in c.emails) DetailLine(emailLabel(e.label), e.text)
        val address = listOf(c.street, c.city, c.region, c.postcode, c.country).filter { it.isNotBlank() }.joinToString(", ")
        if (address.isNotEmpty()) DetailLine("Address", address)
        c.birthday?.let { DetailLine("Birthday", formatContactDate(it)) }
        c.anniversary?.let { DetailLine("Anniversary", formatContactDate(it)) }
        Common(data, onOpen, "contact-details")
    }
}

/** Tags, linked items, the start of the note, and when it was made and changed. */
@Composable
private fun ColumnScope.Common(data: PaneData, onOpen: (RecordId) -> Unit, tag: String) {
    val item = data.item ?: return
    val c = LocalSkin.current.colors
    if (data.tags.isNotEmpty()) DetailLine("Tags", data.tags.joinToString(", ") { it.name })
    for (l in data.linked) Linkish("Linked", "${roleLabel(l.role)} \"${l.title}\"", "$tag-linked-${l.title}") { onOpen(l.id) }
    val note = item.body.lines().filter { it.isNotBlank() }.take(NOTE_LINES).joinToString("\n")
    if (note.isNotEmpty()) Label(note, TextRole.Small, c.secondary, tag = "$tag-note")
    Label(madeAndChanged(item), TextRole.Caption, c.faint)
}

@Composable
private fun Linkish(label: String, text: String, tag: String, onClick: () -> Unit) {
    val skin = LocalSkin.current
    Row {
        Label(label, TextRole.Small, skin.colors.secondary, modifier = Modifier.width(80.dp))
        Label(text, TextRole.Small, skin.colors.link, modifier = Modifier.clickable(onClick = onClick), tag = tag)
    }
}

/** "Every week", "On Tue, Thu", or the rule as written when it is none of the device's choices. */
fun repeatText(rule: String, start: Int): String = when (val choice = repeatChoiceOf(rule, start)) {
    RepeatChoice.Weekdays -> "On " + WEEKDAY_SHORT.filterIndexed { i, _ -> repeatWeekdays(rule, start) and (1 shl i) != 0 }.joinToString(", ")
    RepeatChoice.Other -> rule
    else -> choice.label
}
