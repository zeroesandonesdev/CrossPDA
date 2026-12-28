package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.ScrollPane
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ContactDraft
import org.crosspda.hub.desktop.ContactEntry
import org.crosspda.hub.desktop.EMAIL_LABELS
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.NotebookRow
import org.crosspda.hub.desktop.PHONE_LABELS
import org.crosspda.hub.desktop.contactDraftProblem
import org.crosspda.hub.desktop.ContactField
import org.crosspda.hub.desktop.contactTitleOf
import org.crosspda.hub.desktop.emailLabel
import org.crosspda.hub.desktop.madePrimary
import org.crosspda.hub.desktop.nextLabel
import org.crosspda.hub.desktop.phoneLabel
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.Tabs
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId

// The contact edit window (design D8, D10), as in the mock-up: the name,
// the phones and emails (the radio marks the primary row and moves it to the
// top, since the record format has no primary marker and the device treats
// the first as primary), tabs Address, Dates, Custom and Note, and on the
// side the category, tags, private and links. Only record-format fields.

private const val NAME_WIDTH = 200f
private const val FIELD_WIDTH = 300f
private const val LABEL_WIDTH = 90f
/** The Dates tab (birthday, anniversary). */
private const val DATES_PAGE = 1

private const val TAGS_PAGE = 4
private const val LINKS_PAGE = 5

/**
 * The window over contact [base] (its values when the window opened), as
 * the event window. [customLabels] are the four store-wide custom field
 * names. New saves what is typed (if anything), then opens a new contact
 * ([onSave]'s last argument); Delete moves the contact to the Trash.
 */
@Composable
fun ContactWindow(
    base: ContactDraft,
    customLabels: List<String>,
    tagNames: List<String>,
    notebooks: List<NotebookRow>,
    linked: List<LinkedRow>,
    hits: List<LinkedRow>,
    editable: Boolean,
    saving: Boolean,
    saveProblem: String?,
    onSearch: (String, Int) -> Unit,
    onSave: (ContactDraft, RecordId?, Boolean, LinkRequest?) -> Unit,
    onCancel: () -> Unit,
    onOpen: (RecordId) -> Unit,
    onNew: () -> Unit,
    onLinkNew: (LinkRequest) -> Unit,
    onDelete: () -> Unit,
    /** A new contact, not yet in the store: OK makes it. */
    isNew: Boolean = false,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val state = rememberDraft(base, linked, isNew)
    val d = state.d
    var page by remember { mutableStateOf(0) }
    // First name has the focus first, and when the names' problem is shown.
    val titleFocus = state.focusOf(ContactField.FIRST_NAME)
    /** The next key for a row added here (rows from the contact use the keys below it). */
    var nextKey by remember { mutableStateOf(base.phones.size + base.emails.size) }
    val problemOf = { draft: ContactDraft -> contactDraftProblem(base, draft, isNew) }
    fun save(newAfter: Boolean) = state.ok(saving, problemOf, onCancel, onOpen, onProblem = { p ->
        // The dates are on the Dates tab; the names are always shown.
        if (p.field == ContactField.BIRTHDAY || p.field == ContactField.ANNIVERSARY) page = DATES_PAGE
    }) { onSave(state.d, state.openAfter, newAfter, state.newAfter) }
    val change = { next: ContactDraft ->
        state.d = next
        state.problem = null
    }
    DraftWindow(
        initialFocus = titleFocus,
        title = "Contact",
        tag = "contact-window",
        noun = "contact",
        state = state,
        editable = editable,
        saving = saving,
        saveProblem = saveProblem,
        onOk = { save(false) },
        onCancel = onCancel,
        onOpen = onOpen,
        onNew = onLinkNew,
        footerStart = {
            ActionLink("New", "contact-new", {
                if (state.dirty) {
                    save(true)
                } else {
                    onCancel()
                    onNew()
                }
            }, enabled = editable && !saving && state.openAsk == null && state.newAsk == null)
            if (!isNew) ActionLink("Delete", "contact-delete", onDelete, enabled = editable && !saving)
        },
        top = {
            Label(contactTitleOf(d).ifEmpty { "New contact" }, TextRole.Heading, tag = "contact-shown-name")
            Label("Name", TextRole.Detail, bold = true)
            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                TextBox(
                    d.firstName, { change(d.copy(firstName = it)) }, "contact-FirstName", Modifier.width(NAME_WIDTH.dp), "First name",
                    problem = state.problemAt(ContactField.FIRST_NAME), focusRequester = titleFocus,
                )
                TextBox(d.lastName, { change(d.copy(lastName = it)) }, "contact-LastName", Modifier.width(NAME_WIDTH.dp), "Last name")
            }
            FieldProblem(state.problem, ContactField.FIRST_NAME, "contact")
            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                TextBox(d.company, { change(d.copy(company = it)) }, "contact-Company", Modifier.width(NAME_WIDTH.dp), "Company")
                TextBox(d.jobTitle, { change(d.copy(jobTitle = it)) }, "contact-JobTitle", Modifier.width(NAME_WIDTH.dp), "Job title")
            }
            Label("Contact info", TextRole.Detail, bold = true)
            EntryRows(d.phones, email = false) { change(d.copy(phones = it)) }
            EntryRows(d.emails, email = true) { change(d.copy(emails = it)) }
            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                ActionLink("Add phone", "phone-add", {
                    change(d.copy(phones = d.phones + ContactEntry(nextKey++, PHONE_LABELS.first(), "")))
                })
                ActionLink("Add email", "email-add", {
                    change(d.copy(emails = d.emails + ContactEntry(nextKey++, EMAIL_LABELS.first(), "")))
                })
            }
            // Here until the Contact tab's Organise group (task 15.8).
            Label("Organise", TextRole.Detail, bold = true)
            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp), verticalAlignment = Alignment.CenterVertically) {
                Label("Category", TextRole.Small, c.secondary)
                Label(d.tags.minWithOrNull(compareBy { it.lowercase() }) ?: "None", TextRole.Detail, tag = "contact-category-shown")
                ActionLink("Tags\u2026", "contact-tags", { page = TAGS_PAGE })
                ActionLink("Links\u2026", "contact-links", { page = LINKS_PAGE })
                CheckLine("Private", d.isPrivate, "private") { change(d.copy(isPrivate = it)) }
            }
            NotebookField(d.notebook, notebooks) { change(d.copy(notebook = it)) }
        },
    ) {
        Tabs(listOf("Address", "Dates", "Custom", "Note"), page, "contact-page") { page = it }
        ScrollPane(
            Modifier.width(EDIT_PAGE_WIDTH.dp).heightIn(max = EDIT_PAGE_HEIGHT.dp),
            verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
        ) {
            when (page) {
                0 -> {
                    Field("Street", d.street, "contact-Street") { change(d.copy(street = it)) }
                    Field("City", d.city, "contact-City") { change(d.copy(city = it)) }
                    Field("Region", d.region, "contact-Region") { change(d.copy(region = it)) }
                    Field("Postcode", d.postcode, "contact-Postcode") { change(d.copy(postcode = it)) }
                    Field("Country", d.country, "contact-Country") { change(d.copy(country = it)) }
                }
                DATES_PAGE -> {
                    for ((field, label) in listOf(ContactField.BIRTHDAY to "Birthday", ContactField.ANNIVERSARY to "Anniversary")) {
                        Field(
                            label, if (field == ContactField.BIRTHDAY) d.birthday else d.anniversary, field, "YYYY-MM-DD or MM-DD",
                            problem = state.problemAt(field), focus = state.focusOf(field),
                        ) { change(if (field == ContactField.BIRTHDAY) d.copy(birthday = it) else d.copy(anniversary = it)) }
                        FieldProblem(state.problem, field, "contact", (LABEL_WIDTH.dp + skin.metrics.sDp))
                    }
                    Label("A date without a year (MM-DD) comes every year.", TextRole.Small, c.faint)
                }
                2 -> for (i in 0 until 4) {
                    Field(customLabels.getOrElse(i) { "Custom ${i + 1}" }, d.custom[i], "contact-Custom${i + 1}") { v ->
                        change(d.copy(custom = d.custom.toMutableList().also { it[i] = v }))
                    }
                }
                3 -> TextBox(d.body, { change(d.copy(body = it)) }, "contact-body", Modifier.width(EDIT_PAGE_WIDTH.dp), "Note", lines = 12)
                TAGS_PAGE -> TagsEditor(d.tags, tagNames) { change(d.copy(tags = it)) }
                else -> LinksEditor(d.links, state.names, hits, onSearch, { state.requestOpen(it, onCancel, onOpen) }, { state.requestNew(it, onCancel, onLinkNew) }) { row, add ->
                    change(d.copy(links = changedLinks(d.links, state.names, row, add)))
                }
            }
        }
    }
}

@Composable
private fun Field(
    label: String, value: String, tag: String, placeholder: String = "", problem: Boolean = false, focus: FocusRequester? = null,
    change: (String) -> Unit,
) {
    val skin = LocalSkin.current
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        Label(label, TextRole.Detail, skin.colors.secondary, modifier = Modifier.width(LABEL_WIDTH.dp))
        TextBox(value, change, tag, Modifier.width(FIELD_WIDTH.dp), placeholder, problem = problem, focusRequester = focus)
    }
}

/**
 * The phone or email rows, tagged "phone-<n>" or "email-<n>" by place: the
 * label (a click gives the next, in the device's order), the text, the
 * primary radio and remove.
 */
@Composable
private fun EntryRows(rows: List<ContactEntry>, email: Boolean, change: (List<ContactEntry>) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val kind = if (email) "email" else "phone"
    val order = if (email) EMAIL_LABELS else PHONE_LABELS
    for ((i, row) in rows.withIndex()) key(row.key) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            ActionLink(if (email) emailLabel(row.label) else phoneLabel(row.label), "$kind-label-$i", {
                change(rows.map { if (it.key == row.key) it.copy(label = nextLabel(order, it.label)) else it })
            })
            TextBox(row.text, { t -> change(rows.map { if (it.key == row.key) it.copy(text = t) else it }) }, "$kind-$i", Modifier.width(NAME_WIDTH.dp))
            val primary = i == 0
            Label(
                if (primary) "\u25C9 Primary" else "\u25CB", TextRole.Small, if (primary) c.accent else c.secondary,
                modifier = Modifier.clickable(enabled = !primary) { change(madePrimary(rows, row.key)) }.testTag("$kind-primary-$i"),
            )
            Label(
                "\u00D7", TextRole.Body, c.faint,
                modifier = Modifier.clickable { change(rows.filter { it.key != row.key }) }.padding(skin.metrics.xsDp).testTag("$kind-remove-$i"),
            )
        }
    }
}
