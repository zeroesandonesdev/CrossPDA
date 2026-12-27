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
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// The details pane (design D7, D8) and the edit window (design D10).

/** Default width of a details pane. */
const val DETAILS_WIDTH = 260f

/** A details pane tagged [tag]: a title, the content, and Hide details at the foot. */
@Composable
fun DetailsPane(title: String, tag: String, onHide: () -> Unit, modifier: Modifier = Modifier, content: @Composable ColumnScope.() -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(
        modifier.width(DETAILS_WIDTH.dp).fillMaxHeight().background(c.sidebar).border(1.dp, c.divider)
            .padding(skin.metrics.lDp).testTag(tag),
        verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        Label(title, TextRole.Heading, tag = "$tag-title")
        ScrollPane(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) { content() }
        ActionLink("Hide details", "$tag-hide", onHide)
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

/** A small bordered button for components (the screens' own buttons stay in Controls.kt until rebuilt). */
@Composable
fun ActionLink(label: String, tag: String, onClick: () -> Unit, enabled: Boolean = true, primary: Boolean = false) {
    val skin = LocalSkin.current
    val c = skin.colors
    if (skin.fluent) return FluentButton(label, if (primary) ButtonKind.Accent else ButtonKind.Standard, TextRole.Detail, tag, enabled, onClick = onClick)
    Box(
        Modifier.border(1.dp, if (primary) c.accent else c.divider)
            .background(if (primary && enabled) c.accent else c.background)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp).testTag(tag),
    ) {
        Label(label, TextRole.Detail, when {
            !enabled -> c.faint
            primary -> c.onAccent
            else -> c.text
        })
    }
}

/**
 * An edit window tagged [tag]: content on the left, OK and Cancel (and
 * [extraButtons]) on the right, over a scrim that blocks the window behind.
 * Cancel discards. Escape or the close mark asks Save / Discard / Keep
 * editing when [dirty], and just closes otherwise; Escape again keeps editing.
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
    extraButtons: @Composable ColumnScope.() -> Unit = {},
    side: @Composable ColumnScope.() -> Unit = {},
    content: @Composable ColumnScope.() -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    var asking by remember { mutableStateOf(false) }
    fun close() {
        if (!cancelEnabled) return
        if (dirty) asking = true else onCancel()
    }
    // Escape in the Save / Discard question means Keep editing.
    ModalScrim(refocus = asking, onPreviewKey = {
        if (it.type == KeyEventType.KeyDown && it.key == Key.Escape) {
            if (asking) asking = false else close()
            true
        } else {
            false
        }
    }) {
        Column(dialogSurface().testTag(tag)) {
            Row(
                Modifier.fillMaxWidth().background(if (skin.fluent) c.background else c.header)
                    .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.mDp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Label(title, TextRole.Body, bold = true, modifier = Modifier.weight(1f), tag = "$tag-title")
                Box(closeMark(cancelEnabled) { close() }.padding(horizontal = skin.metrics.sDp).testTag("$tag-close")) {
                    Label("\u2715", TextRole.Body, c.secondary)
                }
            }
            Row(Modifier.padding(skin.metrics.lDp), horizontalArrangement = Arrangement.spacedBy(skin.metrics.lDp)) {
                Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) { content() }
                // Fluent buttons are wider: larger text and padding.
                Column(Modifier.width(if (skin.fluent) 140.dp else 120.dp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    Box(Modifier.fillMaxWidth()) { ActionLink("OK", "$tag-ok", onOk, enabled = okEnabled, primary = true) }
                    ActionLink("Cancel", "$tag-cancel", onCancel, enabled = cancelEnabled)
                    extraButtons()
                    side()
                }
            }
        }
        if (asking) {
            ModalScrim {
                Column(
                    dialogSurface().padding(skin.metrics.xlDp).testTag("$tag-ask"),
                    verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
                ) {
                    Label("Save your changes?", TextRole.Body, bold = true)
                    Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                        ActionLink("Save", "$tag-ask-save", { asking = false; onOk() }, enabled = okEnabled, primary = true)
                        ActionLink("Discard", "$tag-ask-discard", { asking = false; onCancel() })
                        ActionLink("Keep editing", "$tag-ask-keep", { asking = false })
                    }
                }
            }
        }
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
private fun closeMark(enabled: Boolean, onClick: () -> Unit): Modifier {
    val skin = LocalSkin.current
    if (!skin.fluent) return Modifier.clickable(enabled = enabled, onClick = onClick)
    val source = remember { MutableInteractionSource() }
    return fluentSurface(ButtonKind.Subtle, enabled, source).clickable(source, indication = null, enabled = enabled, onClick = onClick)
}
