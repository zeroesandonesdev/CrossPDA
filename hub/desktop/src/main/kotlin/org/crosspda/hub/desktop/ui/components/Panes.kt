package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.Dp
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.RowScope
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.Role

// The details pane (design D7, D8) and the edit window (design D10).

/** Default width of a details pane. */
const val DETAILS_WIDTH = 260f

/**
 * A details pane tagged [tag]: a title and, under it, [typeLine] (what the
 * item is), the content (scrolling), and at the foot Edit... ("[tag]-edit",
 * the accent button, greyed unless [editEnabled]) when [onEdit] is given,
 * and Hide details.
 */
@Composable
fun DetailsPane(
    title: String, tag: String, onHide: () -> Unit, modifier: Modifier = Modifier,
    typeLine: String? = null, onEdit: (() -> Unit)? = null, editEnabled: Boolean = true,
    content: @Composable ColumnScope.() -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(
        modifier.width(DETAILS_WIDTH.dp).fillMaxHeight().background(c.sidebar).border(1.dp, c.divider)
            .padding(skin.metrics.lDp).testTag(tag),
        verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        Column {
            Label(title, TextRole.Heading, tag = "$tag-title")
            if (typeLine != null) Label(typeLine, TextRole.Small, c.secondary, tag = "$tag-type")
        }
        ScrollPane(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) { content() }
        Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            if (onEdit != null) ActionLink("Edit\u2026", "$tag-edit", onEdit, enabled = editEnabled, primary = true)
            ActionLink("Hide details", "$tag-hide", onHide)
        }
    }
}

/**
 * One group of a details pane (tagged [tag]), as the dialog's groups: a
 * line above, its [title] in bold, then its lines.
 */
@Composable
fun PaneGroup(title: String, tag: String? = null, content: @Composable ColumnScope.() -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(
        Modifier.fillMaxWidth().then(if (tag != null) Modifier.testTag(tag) else Modifier),
        verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp),
    ) {
        Box(Modifier.fillMaxWidth().height(1.dp).background(c.divider))
        Label(title, TextRole.Small, c.text, bold = true, modifier = Modifier.padding(top = skin.metrics.xsDp))
        content()
    }
}

/** A label and its value in a details pane. */
@Composable
fun DetailLine(label: String, value: String) {
    val skin = LocalSkin.current
    Row {
        Label(label, TextRole.Small, skin.colors.secondary, modifier = Modifier.width(80.dp))
        Label(value, TextRole.Small)
    }
}

/**
 * The one button look (design D19, 16.2): a small bordered button tagged
 * [tag], the accent button when [primary], on the selected fill when
 * [selected]; Fluent in Native. `ActionButton` and the text `ToolButton`
 * (Controls.kt) draw as this does.
 */
@Composable
fun ActionLink(
    label: String, tag: String, onClick: () -> Unit, enabled: Boolean = true, primary: Boolean = false,
    /** At least this wide (a dialog's footer buttons); the label is centred. */
    minWidth: Dp = Dp.Unspecified,
    selected: Boolean = false,
    /** The name a screen reader says in place of [label], for a symbol ("Previous day" for ◀). */
    description: String? = null,
) {
    val skin = LocalSkin.current
    if (skin.fluent) {
        return FluentButton(label, if (primary) ButtonKind.Accent else ButtonKind.Standard, TextRole.Detail, tag, enabled, selected, minWidth = minWidth, description = description, onClick = onClick)
    }
    ClassicButton(
        label, tag, enabled, primary, selected, minWidth,
        outline = Modifier.focusOutline(), press = Modifier.clickable(enabled = enabled, role = Role.Button, onClick = onClick).then(described(description)),
    )
}

/**
 * [ActionLink]'s Classic look. [outline] goes outside the frame (the focus
 * outline, or nothing for a button that never takes the focus) and [press]
 * inside it. A plain button's border is the secondary colour, which stands
 * out at 3:1 on the background and in a pane.
 */
@Composable
internal fun ClassicButton(
    label: String, tag: String, enabled: Boolean, primary: Boolean, selected: Boolean, minWidth: Dp,
    outline: Modifier, press: Modifier,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val edge = when {
        primary -> accentFillFor(c)
        enabled -> c.secondary
        else -> c.divider
    }
    val fill = when {
        primary && enabled -> accentFillFor(c)
        selected -> c.selected
        else -> c.background
    }
    Box(
        outline.widthIn(min = minWidth).border(1.dp, edge).background(fill).then(press)
            .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp).testTag(tag),
        contentAlignment = Alignment.Center,
    ) {
        Label(label, TextRole.Detail, when {
            !enabled -> c.faint
            primary -> c.onAccent
            else -> c.text
        }, maxLines = 1)
    }
}

/**
 * An edit window tagged [tag], on a [DialogCard] over a scrim that blocks
 * the window behind: [title] in the header, [message] bars, then
 * [content] (the body, which scrolls), and the footer with [footerStart]
 * on the left and Cancel and Save on the right. Cancel discards. Escape or
 * the close mark asks Save / Discard / Keep editing when [dirty], and just
 * closes otherwise; Escape again keeps editing. Save ([okLabel]) is tagged
 * "[tag]-ok". Keys: Ctrl+Enter saves, Ctrl+Tab and Ctrl+Shift+Tab change
 * [tabs] ([dialogKey]); the focus starts in [initialFocus] and Tab past the
 * last control goes back to it. A popup inside (a dropdown) takes the focus
 * while open, so Escape closes it first.
 */
@Composable
fun EditWindow(
    title: String,
    dirty: Boolean,
    tag: String,
    onOk: () -> Unit,
    onCancel: () -> Unit,
    okEnabled: Boolean = true,
    /** False while a save is on its way: the window must stay until it ends. */
    cancelEnabled: Boolean = true,
    /** Footer buttons on the left (Move to Trash and the like). */
    footerStart: @Composable RowScope.() -> Unit = {},
    /** Footer buttons on the right before Cancel (a contact's New). */
    footerEnd: @Composable RowScope.() -> Unit = {},
    /** Bars under the header ([MessageBar]): progress, problems, questions. */
    message: @Composable ColumnScope.() -> Unit = {},
    /** The primary button's name: Save, or OK in a window that saves nothing (About). */
    okLabel: String = "Save",
    /** The box that has the focus when the window opens (the title). */
    initialFocus: FocusRequester? = null,
    tabs: DialogTabs? = null,
    /** A box that gets the focus in place of [initialFocus] when the question closes (a field with a problem). */
    focusFirst: () -> FocusRequester? = { null },
    /** A small line over the header ("Task", "New task"). */
    typeLine: String? = null,
    /** The header in place of [title] (an item's title box); [title] still names the question. */
    header: (@Composable ColumnScope.() -> Unit)? = null,
    /** As [DialogCard]'s. */
    fillHeight: Boolean = false,
    scrollBody: Boolean = true,
    content: @Composable ColumnScope.() -> Unit,
) {
    val skin = LocalSkin.current
    var asking by remember { mutableStateOf(false) }
    // Counts closed questions: the focus goes back into the window (its title) only when one closes.
    var answered by remember { mutableStateOf(0) }
    fun stopAsking() {
        asking = false
        answered++
    }
    val keys = remember { DialogKeyState() }
    fun close() {
        if (!cancelEnabled) return
        if (dirty) asking = true else onCancel()
    }
    val buttonWidth = DIALOG_BUTTON_MIN_WIDTH.dp
    // Escape in the Save / Discard question means Keep editing.
    ModalScrim(refocus = answered, initialFocus = initialFocus, focusFirst = focusFirst, onPreviewKey = {
        if (it.type == KeyEventType.KeyDown && it.key == Key.Escape) {
            if (asking) stopAsking() else close()
            true
        } else if (asking) {
            // The question's own keys: Ctrl+Enter and Ctrl+Tab do nothing there.
            dialogKey(it, keys, onSave = {})
        } else {
            dialogKey(it, keys, onSave = { if (okEnabled) onOk() }, tabs = tabs)
        }
    }) {
        DialogCard(
            tag = tag,
            onClose = { close() },
            closeEnabled = cancelEnabled,
            header = header ?: { Label(title, TextRole.Title, bold = true, tag = "$tag-title") },
            typeLine = typeLine,
            tabs = tabs,
            fillHeight = fillHeight,
            scrollBody = scrollBody,
            message = message,
            footerStart = footerStart,
            footerEnd = {
                footerEnd()
                ActionLink("Cancel", "$tag-cancel", onCancel, enabled = cancelEnabled, minWidth = buttonWidth)
                ActionLink(okLabel, "$tag-ok", onOk, enabled = okEnabled, primary = true, minWidth = buttonWidth)
            },
        ) { content() }
        if (asking) {
            ModalScrim {
                DialogCard(
                    tag = "$tag-ask",
                    onClose = { stopAsking() },
                    width = QUESTION_WIDTH.dp,
                    header = { Label("Save your changes?", TextRole.Body, bold = true, modifier = Modifier.padding(bottom = skin.metrics.mDp)) },
                    footerEnd = {
                        ActionLink("Save", "$tag-ask-save", { stopAsking(); onOk() }, enabled = okEnabled, primary = true)
                        ActionLink("Discard", "$tag-ask-discard", { stopAsking(); onCancel() })
                        ActionLink("Keep editing", "$tag-ask-keep", { stopAsking() })
                    },
                )
            }
        }
    }
}

/** A short dialog's width (About, the PIN dialogs, the start-up notice), in dp. */
const val SMALL_DIALOG_WIDTH = 480f

/**
 * A dialog that edits nothing (About, PIN, Restore, a notice), tagged
 * [tag]: a [DialogCard] [width] dp wide over a scrim on the window's dialog
 * layer, [title] in the header ("[tag]-title"), the [message] bars, the
 * [body] (which scrolls) and the footer's [footerStart] and [footerEnd].
 * Escape and the close mark call [onClose] while [closeEnabled]. The focus
 * starts in [initialFocus] (else on the dialog, until Tab) and Tab stays
 * inside.
 */
@Composable
fun DialogWindow(
    title: String,
    tag: String,
    onClose: () -> Unit,
    footerEnd: @Composable RowScope.() -> Unit,
    width: Dp = DIALOG_WIDTH.dp,
    closeEnabled: Boolean = true,
    initialFocus: FocusRequester? = null,
    /** A change takes the focus back to the dialog (after a question on its own card closes). */
    refocus: Any? = Unit,
    message: @Composable ColumnScope.() -> Unit = {},
    footerStart: @Composable RowScope.() -> Unit = {},
    /** A question on its own card over this one, inside its focus group (so the focus can go to it and come back). */
    over: @Composable BoxScope.() -> Unit = {},
    body: (@Composable ColumnScope.() -> Unit)? = null,
) {
    ModalScrim(initialFocus = initialFocus, refocus = refocus, onPreviewKey = {
        val esc = it.key == Key.Escape
        if (esc && it.type == KeyEventType.KeyDown && closeEnabled) onClose()
        esc
    }) {
        DialogCard(
            tag = tag,
            onClose = onClose,
            closeEnabled = closeEnabled,
            width = width,
            header = { Label(title, TextRole.Title, bold = true, tag = "$tag-title") },
            message = message,
            footerStart = footerStart,
            footerEnd = footerEnd,
            body = body,
        )
        over()
    }
}

/** A dialog's box: a divider border in Classic, a rounded card with a shadow in Fluent. */
@Composable
fun dialogSurface(): Modifier {
    val skin = LocalSkin.current
    val c = skin.colors
    if (!skin.fluent) return Modifier.background(c.background).border(1.dp, c.divider)
    val shape = RoundedCornerShape(skin.metrics.cornerLargeDp)
    return Modifier.shadow(skin.metrics.xlDp, shape).clip(shape).background(c.background).border(1.dp, c.divider, shape)
}

/** The close mark's click area: plain in Classic, a rounded hover tint in Fluent. */
@Composable
internal fun closeMark(enabled: Boolean, onClick: () -> Unit): Modifier {
    val skin = LocalSkin.current
    // A button named "Close" to screen readers (never a Tab stop: Escape closes the window).
    val named = Modifier.semantics { contentDescription = "Close" }
    if (!skin.fluent) return Modifier.clickable(enabled = enabled, role = Role.Button, onClick = onClick).then(named)
    val source = remember { MutableInteractionSource() }
    return fluentSurface(ButtonKind.Subtle, enabled, source).clickable(source, indication = null, enabled = enabled, role = Role.Button, onClick = onClick).then(named)
}
