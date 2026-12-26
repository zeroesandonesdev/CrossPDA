package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.addDays

/**
 * A task's fields as the device's task view offers them: done, due date
 * (with the device's quick choices), priority 1-5, and subtasks. A
 * repeating task is ticked for its next (or missed) date and keeps its due
 * date; its rule is shown, and changed in the Details panel (task 9.4).
 */
@Composable
fun TaskFields(model: AppModel, item: Item, today: Int, canEdit: Boolean = true) = key(item.id) {
    val p = LocalSkin.current.colors
    val editable = model.editable && canEdit
    val repeating = item.repeatRule.isNotEmpty()
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        model.parentTask?.let { parent ->
            Row(Modifier.clickable { model.select(parent.id) }.testTag("parent-task")) { Label("Subtask of: ${parent.title}", TextRole.Detail, p.link) }
        }
        if (model.selectedRepeats) {
            // As the device: Done completes the missed date if there is one, else the next; Skip passes the missed one over.
            val missed = model.missedDue
            val next = model.nextDue
            val target = if (missed != 0) missed else next
            Label("Repeats: ${item.repeatRule}" + if (next != 0) ", next due ${formatDate(next)}" else ", no more dates", TextRole.Detail, p.secondary)
            if (missed != 0) Label("Missed: ${formatDate(missed)}", TextRole.Detail, p.secondary)
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                ActionButton(if (target != 0) "Done for ${formatDate(target)}" else "Done", "task-done", editable && target != 0) { model.toggleDone(item.id, true, target) }
                if (missed != 0) ActionButton("Skip missed", "task-skip", editable) { model.skipMissed(item.id) }
            }
        } else {
            TickBox(item.done, "Done", "task-done", editable) { model.toggleDone(item.id, !item.done) }
        }

        var typed by remember { mutableStateOf(item.dueDate?.let { formatDate(it) }.orEmpty()) }
        var shown by remember { mutableStateOf(typed) }
        var bad by remember { mutableStateOf(false) }
        // A new due date (a sync, or a quick choice) replaces the box only while nothing half-typed is in it.
        LaunchedEffect(item.dueDate) {
            val now = item.dueDate?.let { formatDate(it) }.orEmpty()
            if (typed == shown) typed = now
            shown = now
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Label("Due", TextRole.Detail, p.secondary)
            // The box then shows the date as written, so a later synced change replaces it.
            val set = {
                val d = parseDate(typed)
                if (d == null) {
                    bad = true
                } else {
                    model.setDueDate(item.id, d)
                    typed = formatDate(d)
                }
            }
            TextInput(typed, { typed = it; bad = false }, "due-input", placeholder = "YYYY-MM-DD", enabled = editable, onSubmit = set)
            ActionButton("Set", "due-set", editable, onClick = set)
        }
        if (bad) Label("Type a date as YYYY-MM-DD", TextRole.Small, p.secondary)
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            // The device's quick choices (design D40): Week today is the same weekday next week.
            ActionButton("Today", "due-today", editable && today != 0) { model.setDueDate(item.id, today); typed = formatDate(today) }
            ActionButton("Tomorrow", "due-tomorrow", editable && today != 0) {
                addDays(today, 1).let { model.setDueDate(item.id, it); typed = formatDate(it) }
            }
            ActionButton("Week today", "due-week", editable && today != 0) {
                addDays(today, 7).let { model.setDueDate(item.id, it); typed = formatDate(it) }
            }
            // A repeating task counts from its due date, so it can't lose it.
            ActionButton("No due date", "due-none", editable && !repeating && item.dueDate != null) { model.setDueDate(item.id, null); typed = "" }
        }

        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Label("Priority", TextRole.Detail, p.secondary)
            for (n in 1..5) ActionButton("$n", "priority-$n", editable, selected = item.priority == n) { model.setPriority(item.id, n) }
        }

        Spacer(Modifier.width(1.dp))
        Label("Subtasks", TextRole.Body, bold = true)
        for (s in model.subtasks) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                TickBox(s.done, s.title, "subtask-${s.title}", editable) { model.toggleDone(s.id, !s.done) }
                Row(Modifier.clickable { model.select(s.id) }.testTag("open-${s.title}")) { Label("Open", TextRole.Small, p.link) }
                Row(Modifier.clickable(enabled = editable) { model.removeFromParent(s.id) }.testTag("unlink-${s.title}")) {
                    Label("Remove from task", TextRole.Small, p.faint)
                }
            }
        }
        var newSub by remember { mutableStateOf("") }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            val add = {
                model.addSubtask(item.id, newSub)
                newSub = ""
            }
            TextInput(newSub, { newSub = it }, "subtask-input", placeholder = "New subtask", enabled = editable, onSubmit = add)
            ActionButton("Add", "subtask-add", editable && newSub.isNotBlank(), onClick = add)
        }
    }
}
