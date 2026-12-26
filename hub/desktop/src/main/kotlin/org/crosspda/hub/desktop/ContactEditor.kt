package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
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

/** The device's label order for a new or changed phone (PimRecordContact.cpp kPhoneLabels) and email. */
private val PHONE_LABELS = listOf(3, 1, 2, 4, 5, 6, 0)
private val EMAIL_LABELS = listOf(0, 1, 2)

fun phoneLabel(label: Int): String = when (label) {
    1 -> "Work phone"
    2 -> "Home phone"
    3 -> "Mobile"
    4 -> "Main phone"
    5 -> "Fax"
    6 -> "Pager"
    else -> "Phone"
}

fun emailLabel(label: Int): String = when (label) {
    1 -> "Work email"
    2 -> "Home email"
    else -> "Email"
}

private fun nextLabel(order: List<Int>, label: Int): Int = order[(order.indexOf(label).coerceAtLeast(0) + 1) % order.size]

/**
 * A contact's fields as the device's contact view edits them: names (which
 * name the contact), company and job title, phones and emails with labels,
 * the address, birthday and anniversary (a date may have no year), and the
 * four custom fields. One-line fields are newest-wins; a phone or email is
 * changed only if it still holds what was shown.
 */
@Composable
fun ContactFields(model: AppModel, item: Item, canEdit: Boolean = true) = key(item.id) {
    val p = LocalSkin.current.colors
    val editable = model.editable && canEdit
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Label(displayTitle(item), TextRole.EditorTitle, bold = true)
        for (f in listOf(ContactText.FirstName, ContactText.LastName, ContactText.Company, ContactText.JobTitle)) TextRow(model, item, f, f.label, editable)

        LabelledList(model, item, email = false, editable)
        LabelledList(model, item, email = true, editable)

        Label("Address", TextRole.Body, bold = true)
        for (f in listOf(ContactText.Street, ContactText.City, ContactText.Region, ContactText.Postcode, ContactText.Country)) TextRow(model, item, f, f.label, editable)

        for (birthday in listOf(true, false)) {
            val date = if (birthday) item.birthday else item.anniversary
            val name = if (birthday) "Birthday" else "Anniversary"
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Label(name, TextRole.Detail, p.secondary)
                ValueBox(date?.let { formatContactDate(it) }.orEmpty(), name.lowercase(), "YYYY-MM-DD or MM-DD", editable, "Type YYYY-MM-DD, or MM-DD for no year", ::parseContactDate) {
                    model.setContactDate(item.id, birthday, it)
                }
                ActionButton("Clear", "${name.lowercase()}-clear", editable && date != null) { model.setContactDate(item.id, birthday, null) }
            }
        }

        val custom = listOf(ContactText.Custom1, ContactText.Custom2, ContactText.Custom3, ContactText.Custom4)
        for ((i, f) in custom.withIndex()) TextRow(model, item, f, model.customLabels.getOrElse(i) { f.label }, editable)

        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            ActionButton("Move to Trash", "contact-delete", editable) { model.trashItem(item.id) }
        }
    }
}

@Composable
private fun TextRow(model: AppModel, item: Item, field: ContactText, label: String, editable: Boolean) {
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        Label(label, TextRole.Detail, LocalSkin.current.colors.secondary)
        SavedLine(field.get(item), "contact-${field.name}", editable) { _, typed, done -> model.setContactText(item.id, field, typed, done) }
    }
}

@Composable
private fun LabelledList(model: AppModel, item: Item, email: Boolean, editable: Boolean) {
    val p = LocalSkin.current.colors
    val list = if (email) item.emails else item.phones
    val order = if (email) EMAIL_LABELS else PHONE_LABELS
    val kind = if (email) "email" else "phone"
    Label(if (email) "Emails" else "Phones", TextRole.Body, bold = true)
    // Rows keep their typing when another row goes: each is keyed by an identity that follows its own saves.
    val keys = remember { RowKeys() }
    val rowKeys = keys.match(list.map { it.text })
    for ((i, entry) in list.withIndex()) {
        val rowKey = rowKeys[i]
        key(rowKey) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                // Clicking the label gives the next one, in the device's order.
                ActionButton(if (email) emailLabel(entry.label) else phoneLabel(entry.label), "$kind-label-$i", editable) {
                    model.relabel(item.id, email, entry.text, nextLabel(order, entry.label))
                }
                SavedLine(entry.text, "$kind-$i", editable) { was, typed, done ->
                    val text = typed.trim()
                    keys.sent(rowKey, text)
                    model.changeLabelled(item.id, email, was, entry.label, typed) { why ->
                        // Not written: the row's text won't arrive, so it mustn't claim another entry.
                        if (why != null) keys.unsent(rowKey, text)
                        done(why)
                    }
                }
                Row(Modifier.clickable(enabled = editable) { model.removeLabelled(item.id, email, entry.text) }.padding(4.dp).testTag("$kind-remove-$i")) {
                    Label("×", TextRole.Body, p.faint)
                }
            }
        }
    }
    var label by remember { mutableStateOf(order.first()) }
    var text by remember { mutableStateOf("") }
    val add = {
        model.addLabelled(item.id, email, label, text)
        text = ""
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        ActionButton(if (email) emailLabel(label) else phoneLabel(label), "$kind-new-label", editable) { label = nextLabel(order, label) }
        TextInput(text, { text = it }, "$kind-new", placeholder = if (email) "Add an email" else "Add a phone", enabled = editable, onSubmit = add)
        ActionButton("Add", "$kind-add", editable && text.isNotBlank(), onClick = add)
    }
}

/**
 * Stable keys for phone or email rows, matched to the store's list by text:
 * a row whose own save sent a text keeps its key when that text arrives, a
 * row whose text is unchanged keeps its key, an entry changed in place keeps
 * the key of its place if that is free, and any other entry gets a new key. Called during composition; the same list gives the
 * same keys.
 */
class RowKeys {
    private var rows: List<Pair<Int, String>> = emptyList()
    private val sentBy = java.util.concurrent.ConcurrentHashMap<Int, String>() // unsent() comes from the store worker
    private var next = 0

    fun sent(key: Int, text: String) {
        sentBy[key] = text
    }

    /** A save that wasn't written. */
    fun unsent(key: Int, text: String) {
        sentBy.remove(key, text)
    }

    fun match(texts: List<String>): List<Int> {
        val free = rows.toMutableList()
        val out = IntArray(texts.size) { -1 }
        // First the rows whose own saves these texts are, then rows still showing the same text.
        for ((i, t) in texts.withIndex()) {
            val at = free.indexOfFirst { (k, _) -> sentBy[k] == t }
            if (at >= 0) out[i] = free.removeAt(at).first.also { sentBy.remove(it) }
        }
        for ((i, t) in texts.withIndex()) {
            if (out[i] >= 0) continue
            val at = free.indexOfFirst { it.second == t }
            if (at >= 0) out[i] = free.removeAt(at).first
        }
        // An entry a sync changed in place keeps its row (and any typing there), if that row is free.
        for (i in texts.indices) {
            if (out[i] >= 0) continue
            val old = rows.getOrNull(i)?.first
            out[i] = if (old != null && free.removeIf { it.first == old }) old else next++
        }
        rows = texts.indices.map { out[it] to texts[it] }
        return out.toList()
    }
}
