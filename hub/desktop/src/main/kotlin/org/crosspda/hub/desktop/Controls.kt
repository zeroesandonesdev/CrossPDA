package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp

/** A bordered button that does nothing while [enabled] is false. */
@Composable
fun ActionButton(label: String, tag: String, enabled: Boolean = true, selected: Boolean = false, onClick: () -> Unit) {
    val p = LocalSkin.current.colors
    Box(
        Modifier.border(1.dp, if (enabled) p.secondary else p.divider)
            .background(if (selected) p.selected else androidx.compose.ui.graphics.Color.Transparent)
            .clickable(enabled = enabled, onClick = onClick).padding(horizontal = 10.dp, vertical = 4.dp).testTag(tag),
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
    val p = LocalSkin.current.colors
    val action by rememberUpdatedState(onClick)
    Box(
        Modifier.border(1.dp, if (enabled) p.secondary else p.divider)
            .pointerInput(enabled) { if (enabled) detectTapGestures { action() } }
            .semantics { if (enabled) onClick { action(); true } }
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
    val p = LocalSkin.current.colors
    Box(modifier.border(1.dp, p.divider).padding(horizontal = 6.dp, vertical = 4.dp)) {
        if (value.isEmpty() && placeholder.isNotEmpty()) Label(placeholder, TextRole.Detail, p.faint)
        BasicTextField(
            value, onChange, singleLine = true, readOnly = !enabled,
            textStyle = LocalSkin.current.style(TextRole.Detail, p.text), cursorBrush = SolidColor(p.text),
            modifier = Modifier.width(220.dp).testTag(tag).onPreviewKeyEvent {
                if (it.type == KeyEventType.KeyDown && (it.key == Key.Enter || it.key == Key.NumPadEnter)) {
                    if (enabled) onSubmit()
                    true
                } else {
                    false
                }
            },
        )
    }
}

/** A tick box with a label; clicking either toggles it. */
@Composable
fun TickBox(checked: Boolean, label: String, tag: String, enabled: Boolean = true, onToggle: () -> Unit) {
    val p = LocalSkin.current.colors
    Row(Modifier.clickable(enabled = enabled, onClick = onToggle).padding(vertical = 2.dp).testTag(tag), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(16.dp).border(1.dp, if (enabled) p.secondary else p.divider), contentAlignment = Alignment.Center) {
            if (checked) Label("✓", TextRole.Small)
        }
        Spacer(Modifier.width(6.dp))
        Label(label, TextRole.Body, if (checked) p.faint else p.text)
    }
}
