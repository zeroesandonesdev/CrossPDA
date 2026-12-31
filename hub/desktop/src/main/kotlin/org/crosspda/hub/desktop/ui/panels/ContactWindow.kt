package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ProjectLine
import org.crosspda.hub.desktop.ContactDraft
import org.crosspda.hub.desktop.ContactEntry
import org.crosspda.hub.desktop.ContactField
import org.crosspda.hub.desktop.EMAIL_LABELS
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.NotebookRow
import org.crosspda.hub.desktop.PHONE_LABELS
import org.crosspda.hub.desktop.contactDraftProblem
import org.crosspda.hub.desktop.contactTitleOf
import org.crosspda.hub.desktop.emailLabel
import org.crosspda.hub.desktop.madePrimary
import org.crosspda.hub.desktop.phoneLabel
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.DateField
import org.crosspda.hub.desktop.ui.components.DialogTabs
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.PrimaryMark
import org.crosspda.hub.desktop.ui.components.RemoveMark
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId

// The contact edit window (design D8, D10), as mock-up views (d) and (k):
// the name built from the name fields in the header; tabs Contact, Address,
// Dates, Custom, Note and Links. The Contact tab has the names, the phones
// and emails (the radio marks the primary row and moves it to the top,
// since the record format has no primary marker and the device treats the
// first as primary) and Organise. Only record-format fields.

/** The tabs: Contact, Address, Dates, Custom, Note, Links. */
private const val CONTACT_PAGE = 0
private const val ADDRESS_PAGE = 1
private const val DATES_PAGE = 2
private const val CUSTOM_PAGE = 3
private const val NOTE_PAGE = 4

/** A phone or email row's label dropdown: wide enough for "Work phone". */
private const val ENTRY_LABEL_WIDTH = 132f

/**
 * The window over contact [base] (its values when the window opened), as
 * the event window. [customLabels] are the four store-wide custom field
 * names; [today] (YYYYMMDD) the model's today, the month the date pickers
 * open on. New saves what is typed (if anything), then opens a new contact
 * ([onSave]'s third argument); Move to Trash moves the contact to the Trash.
 */
@Composable
fun ContactWindow(
    base: ContactDraft,
    customLabels: List<String>,
    today: Int,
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
    /** A new contact, not yet in the store: Save makes it. */
    isNew: Boolean = false,
    /** Every project, for the Projects row (6.4). */
    projects: List<ProjectLine> = emptyList(),
) {
    val state = rememberDraft(base, linked, isNew)
    val d = state.d
    var page by remember { mutableStateOf(CONTACT_PAGE) }
    // First name has the focus first, and when the names' problem is shown.
    val nameFocus = state.focusOf(ContactField.FIRST_NAME)
    val boxes = remember { TypedBoxes() }
    /** The next key for a row added here (rows from the contact use the keys below it). */
    var nextKey by remember { mutableStateOf(base.phones.size + base.emails.size) }
    val problemOf = { draft: ContactDraft -> contactDraftProblem(base, draft, isNew) }
    fun save(newAfter: Boolean) {
        // Text left in the "+ Tag" box: Save adds it (leaving the box does too).
        if (boxes.tag.isNotBlank()) state.d = state.d.copy(tags = withTag(state.d.tags, boxes.tag))
        boxes.tag = ""
        state.ok(saving, problemOf, onCancel, onOpen, onProblem = { p ->
            page = if (p.field == ContactField.BIRTHDAY || p.field == ContactField.ANNIVERSARY) DATES_PAGE else CONTACT_PAGE
        }) { onSave(state.d, state.openAfter, newAfter, state.newAfter) }
    }
    val change = { next: ContactDraft ->
        state.d = next
        state.problem = null
    }
    val typing = boxes.tag.isNotBlank()
    DraftWindow(
        initialFocus = nameFocus,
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
        footerStart = { if (!isNew) ActionLink("Move to Trash", "contact-delete", onDelete, enabled = editable && !saving) },
        footerEnd = {
            ActionLink("New", "contact-new", {
                if (state.dirty || typing) {
                    save(true)
                } else {
                    onCancel()
                    onNew()
                }
            }, enabled = editable && !saving && state.openAsk == null && state.newAsk == null)
        },
        typeLine = if (isNew) "New contact" else "Contact",
        header = { Label(contactTitleOf(d).ifEmpty { "New contact" }, TextRole.Title, bold = true, tag = "contact-shown-name") },
        // The Note tab shows a dot when there is a note, the Links tab how many links.
        tabs = DialogTabs(
            listOf("Contact", "Address", "Dates", "Custom", "Note", "Links"), page, "contact-page",
            badges = listOf(null, null, null, null, if (d.body.isNotBlank()) "" else null, d.links.size.takeIf { it > 0 }?.toString()),
        ) { page = it },
        // One height for every tab, so the card doesn't jump; the note fills it.
        fillHeight = true,
        scrollBody = page != NOTE_PAGE,
        typing = typing,
    ) {
        when (page) {
            CONTACT_PAGE -> ContactPage(d, state, tagNames, notebooks, boxes, { nextKey++ }, {
                DraftProjects(state, d.projects, d.newProjects, projects, onCancel, onOpen) { p, n -> state.d = state.d.copy(projects = p, newProjects = n) }
            }, change)
            ADDRESS_PAGE -> FieldGroup("Address", "contact-address") {
                Field("Street", d.street, "contact-Street") { change(d.copy(street = it)) }
                Field("City", d.city, "contact-City") { change(d.copy(city = it)) }
                Field("Region", d.region, "contact-Region") { change(d.copy(region = it)) }
                Field("Postcode", d.postcode, "contact-Postcode") { change(d.copy(postcode = it)) }
                Field("Country", d.country, "contact-Country") { change(d.copy(country = it)) }
            }
            DATES_PAGE -> FieldGroup("Dates", "contact-dates") {
                val day = localDate(today)
                for ((field, label) in listOf(ContactField.BIRTHDAY to "Birthday", ContactField.ANNIVERSARY to "Anniversary")) {
                    FieldRow(label) {
                        DateField(
                            if (field == ContactField.BIRTHDAY) d.birthday else d.anniversary,
                            { change(if (field == ContactField.BIRTHDAY) d.copy(birthday = it) else d.copy(anniversary = it)) },
                            field, day,
                            problem = state.problem?.takeIf { it.field == field }?.text, focusRequester = state.focusOf(field), problemTag = "contact-problem", yearless = true,
                        )
                    }
                }
                FieldRow("") { Label("MM-DD for no year: it comes every year. A picked day keeps no year; type one if you know it.", TextRole.Small, LocalSkin.current.colors.secondary, tag = "contact-dates-hint") }
            }
            CUSTOM_PAGE -> FieldGroup("Custom fields", "contact-custom") {
                for (i in 0 until 4) {
                    Field(customLabels.getOrElse(i) { "Custom ${i + 1}" }, d.custom[i], "contact-Custom${i + 1}") { v ->
                        change(d.copy(custom = d.custom.toMutableList().also { it[i] = v }))
                    }
                }
            }
            NOTE_PAGE -> TextBox(d.body, { change(d.copy(body = it)) }, "contact-body", Modifier.fillMaxWidth().weight(1f), "Note", fillHeight = true)
            else -> LinksEditor(d.links, state.names, hits, onSearch, { state.requestOpen(it, onCancel, onOpen) }, { state.requestNew(it, onCancel, onLinkNew) }) { row, add ->
                change(d.copy(links = changedLinks(d.links, state.names, row, add)))
            }
        }
    }
}

/** The Contact tab: Name, Phone and email, Organise. */
@Composable
private fun ContactPage(
    d: ContactDraft, state: DraftState<ContactDraft>, tagNames: List<String>, notebooks: List<NotebookRow>, boxes: TypedBoxes,
    newKey: () -> Int, projectsRow: @Composable () -> Unit, change: (ContactDraft) -> Unit,
) {
    val skin = LocalSkin.current
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    FieldGroup("Name", "contact-name") {
        Row(horizontalArrangement = gap) {
            TextBox(
                d.firstName, { change(d.copy(firstName = it)) }, "contact-FirstName", Modifier.weight(1f), "First name",
                problem = state.problemAt(ContactField.FIRST_NAME), focusRequester = state.focusOf(ContactField.FIRST_NAME),
            )
            TextBox(d.lastName, { change(d.copy(lastName = it)) }, "contact-LastName", Modifier.weight(1f), "Last name")
        }
        FieldProblem(state.problem, ContactField.FIRST_NAME, "contact")
        Row(horizontalArrangement = gap) {
            TextBox(d.company, { change(d.copy(company = it)) }, "contact-Company", Modifier.weight(1f), "Company")
            TextBox(d.jobTitle, { change(d.copy(jobTitle = it)) }, "contact-JobTitle", Modifier.weight(1f), "Job title")
        }
    }
    FieldGroup("Phone and email", "contact-entries") {
        EntryRows(d.phones, email = false) { change(d.copy(phones = it)) }
        EntryRows(d.emails, email = true) { change(d.copy(emails = it)) }
        Row(horizontalArrangement = gap) {
            ActionLink("Add phone", "phone-add", { change(d.copy(phones = d.phones + ContactEntry(newKey(), PHONE_LABELS.first(), ""))) })
            ActionLink("Add email", "email-add", { change(d.copy(emails = d.emails + ContactEntry(newKey(), EMAIL_LABELS.first(), ""))) })
        }
    }
    FieldGroup("Organise", "contact-organise") {
        FieldRow("Notebook") { NotebookDropDown(d.notebook, notebooks) { change(d.copy(notebook = it)) } }
        FieldRow("Category and tags") { TagChips(d.tags, tagNames, boxes.tag, { boxes.tag = it }) { change(d.copy(tags = it)) } }
        projectsRow()
        FieldRow("Private") { CheckLine("Private item", d.isPrivate, "private") { change(d.copy(isPrivate = it)) } }
    }
}

/** A labelled one-line field filling the row, its box tagged [tag]. */
@Composable
private fun Field(label: String, value: String, tag: String, change: (String) -> Unit) {
    FieldRow(label) { TextBox(value, change, tag, Modifier.fillMaxWidth()) }
}

/**
 * The phone or email rows, tagged "phone-<n>" or "email-<n>" by place: the
 * label dropdown ("[kind]-label-<n>", rows "[kind]-label-<n>-<name>") of
 * the device's labels, the text, the Primary radio ("[kind]-primary-<n>")
 * and the remove mark ("[kind]-remove-<n>"). A label the device has but
 * this list doesn't name is shown as "Other" and kept until another is picked.
 */
@Composable
private fun EntryRows(rows: List<ContactEntry>, email: Boolean, change: (List<ContactEntry>) -> Unit) {
    val skin = LocalSkin.current
    val kind = if (email) "email" else "phone"
    val order = if (email) EMAIL_LABELS else PHONE_LABELS
    for ((i, row) in rows.withIndex()) key(row.key) {
        val labels = if (row.label in order) order else order + row.label
        val names = labels.map { l -> if (email) emailLabel(l) else phoneLabel(l) }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            // A fixed width: the rows' boxes line up, and the dropdown doesn't take the number's room.
            DropDown(
                names, labels.indexOf(row.label), "$kind-label-$i",
                itemTags = names.map { "$kind-label-$i-$it" }, width = ENTRY_LABEL_WIDTH.dp,
                onSelect = { n -> change(rows.map { if (it.key == row.key) it.copy(label = labels[n]) else it }) },
            )
            TextBox(row.text, { t -> change(rows.map { if (it.key == row.key) it.copy(text = t) else it }) }, "$kind-$i", Modifier.weight(1f))
            PrimaryMark(i == 0, "$kind-primary-$i") { change(madePrimary(rows, row.key)) }
            RemoveMark("this ${if (email) "email" else "phone"}", "$kind-remove-$i") { change(rows.filter { it.key != row.key }) }
        }
    }
}
