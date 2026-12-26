package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

/**
 * A text box tagged [tag], as wide as [modifier] makes it. One line: Enter
 * calls [onSubmit]. [lines] > 1: several lines, Enter starts a new one, at
 * least [lines] rows high. [problem] draws the border in the today colour.
 */
@Composable
fun TextBox(
    value: String, onChange: (String) -> Unit, tag: String, modifier: Modifier = Modifier, placeholder: String = "",
    enabled: Boolean = true, lines: Int = 1, problem: Boolean = false, onSubmit: () -> Unit = {},
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val minHeight = skin.metrics.rowHeightDp * lines
    Box(
        modifier.border(1.dp, if (problem) c.today else c.divider).heightIn(min = if (lines > 1) minHeight else 0.dp)
            .padding(horizontal = skin.metrics.sDp + skin.metrics.xsDp, vertical = skin.metrics.xsDp + skin.metrics.xsDp),
    ) {
        if (value.isEmpty() && placeholder.isNotEmpty()) Label(placeholder, TextRole.Detail, c.faint)
        BasicTextField(
            value, onChange, singleLine = lines == 1, readOnly = !enabled,
            textStyle = skin.style(TextRole.Detail, if (enabled) c.text else c.faint), cursorBrush = SolidColor(c.text),
            modifier = Modifier.fillMaxWidth().testTag(tag).onPreviewKeyEvent {
                if (lines == 1 && it.type == KeyEventType.KeyDown && (it.key == Key.Enter || it.key == Key.NumPadEnter)) {
                    if (enabled) onSubmit()
                    true
                } else {
                    false
                }
            },
        )
    }
}
