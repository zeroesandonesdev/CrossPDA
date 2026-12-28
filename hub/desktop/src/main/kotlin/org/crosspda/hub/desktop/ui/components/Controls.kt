package org.crosspda.hub.desktop.ui.components

import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.selection.toggleable
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.Role

// The older screens' buttons, text box and tick box (moved here from the
// desktop package for task 14.2, so they take the skin's style too).

/** A bordered button that does nothing while [enabled] is false. */
@Composable
fun ActionButton(label: String, tag: String, enabled: Boolean = true, selected: Boolean = false, onClick: () -> Unit) {
    if (LocalSkin.current.fluent) return FluentButton(label, ButtonKind.Standard, TextRole.Detail, tag, enabled, selected, onClick = onClick)
    val p = LocalSkin.current.colors
    Box(
        Modifier.focusOutline().border(1.dp, if (enabled) p.secondary else p.divider)
            .background(if (selected) p.selected else androidx.compose.ui.graphics.Color.Transparent)
            .clickable(enabled = enabled, role = Role.Button, onClick = onClick).padding(horizontal = 10.dp, vertical = 4.dp).testTag(tag),
    ) {
        Label(label, TextRole.Detail, if (enabled) p.text else p.faint)
    }
}

/**
 * A toolbar button that never takes focus, so the text field keeps its
 * selection (a focusable button would collapse it before the click lands).
 */
@Composable
fun ToolButton(label: String, tag: String, enabled: Boolean, onClick: () -> Unit) {
    val skin = LocalSkin.current
    val p = skin.colors
    val action by rememberUpdatedState(onClick)
    val press = Modifier.pointerInput(enabled) { if (enabled) detectTapGestures { action() } }
        .semantics { role = Role.Button; if (enabled) onClick { action(); true } }
    if (skin.fluent) {
        // Hover only: a press interaction would need a focusable clickable.
        val source = remember { MutableInteractionSource() }
        Box(
            Modifier.heightIn(min = skin.metrics.rowHeightDp).then(fluentSurface(ButtonKind.Standard, enabled, source)).then(press)
                .fluentButtonPadding().testTag(tag),
            contentAlignment = Alignment.Center,
        ) {
            Label(label, TextRole.Detail, fluentLabelColor(ButtonKind.Standard, enabled))
        }
        return
    }
    Box(
        Modifier.border(1.dp, if (enabled) p.secondary else p.divider)
            .then(press)
            .padding(horizontal = 10.dp, vertical = 4.dp).testTag(tag),
    ) {
        Label(label, TextRole.Detail, if (enabled) p.text else p.faint)
    }
}

/** A one-line text box; Enter calls [onSubmit]. */
@Composable
fun TextInput(
    value: String, onChange: (String) -> Unit, tag: String, modifier: Modifier = Modifier, placeholder: String = "",
    enabled: Boolean = true, onSubmit: () -> Unit = {},
) {
    val skin = LocalSkin.current
    val p = skin.colors
    val source = remember { MutableInteractionSource() }
    FieldFrame(
        modifier, source, problem = false, multiLine = false,
        classic = Modifier.border(1.dp, p.divider).padding(horizontal = 6.dp, vertical = 4.dp),
        fluentMinHeight = skin.metrics.rowHeightDp,
    ) {
        if (value.isEmpty() && placeholder.isNotEmpty()) Label(placeholder, TextRole.Detail, p.faint)
        BasicTextField(
            value, onChange, singleLine = true, readOnly = !enabled,
            textStyle = skin.style(TextRole.Detail, p.text), cursorBrush = SolidColor(p.text), interactionSource = source,
            modifier = Modifier.width(220.dp).testTag(tag).submitOnEnter(singleLine = true, enabled, onSubmit),
        )
    }
}

/** A tick box with a label; clicking either toggles it. */
@Composable
fun TickBox(checked: Boolean, label: String, tag: String, enabled: Boolean = true, onToggle: () -> Unit) {
    val skin = LocalSkin.current
    val p = skin.colors
    if (skin.fluent) {
        val source = remember { MutableInteractionSource() }
        Row(
            Modifier.focusOutline().toggleable(checked, source, indication = null, enabled = enabled, role = Role.Checkbox) { onToggle() }.padding(vertical = skin.metrics.xsDp).testTag(tag),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            FluentCheckMark(checked, enabled, source)
            Spacer(Modifier.width(skin.metrics.mDp))
            Label(label, TextRole.Body, if (checked) p.faint else p.text)
        }
        return
    }
    Row(Modifier.focusOutline().toggleable(checked, enabled = enabled, role = Role.Checkbox) { onToggle() }.padding(vertical = 2.dp).testTag(tag), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(16.dp).border(1.dp, if (enabled) p.secondary else p.divider), contentAlignment = Alignment.Center) {
            if (checked) Label("✓", TextRole.Small)
        }
        Spacer(Modifier.width(6.dp))
        Label(label, TextRole.Body, if (checked) p.faint else p.text)
    }
}
