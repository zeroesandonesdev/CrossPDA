package org.crosspda.hub.desktop.ui.components

import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.foundation.layout.widthIn
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

/** The width of a divider or frame line, in dp. */
const val LINE_WIDTH = 1f

/** Text in the skin's style for [role]. */
@Composable
fun Label(
    s: String, role: TextRole = TextRole.Body, color: Color = LocalSkin.current.colors.text, bold: Boolean = false,
    tag: String? = null, maxLines: Int = Int.MAX_VALUE, modifier: Modifier = Modifier,
) = BasicText(
    s, modifier.then(if (tag != null) Modifier.testTag(tag) else Modifier),
    style = LocalSkin.current.style(role, color, bold), maxLines = maxLines,
    overflow = if (maxLines == Int.MAX_VALUE) TextOverflow.Clip else TextOverflow.Ellipsis,
)

/** A bordered text button. */
@Composable
fun Button(label: String, onClick: () -> Unit) {
    val skin = LocalSkin.current
    if (skin.fluent) return FluentButton(label, ButtonKind.Standard, TextRole.Body, onClick = onClick)
    Box(
        Modifier.border(1.dp, skin.colors.secondary).clickable(onClick = onClick)
            .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp + skin.metrics.xsDp),
    ) {
        Label(label)
    }
}

/** [description] as the control's screen reader name, or nothing when null. */
internal fun described(description: String?): Modifier =
    if (description == null) Modifier else Modifier.semantics { contentDescription = description }

/** A Fluent button with a text label tagged [tag] (none if null). */
@Composable
internal fun FluentButton(
    label: String, kind: ButtonKind, role: TextRole, tag: String? = null, enabled: Boolean = true, selected: Boolean = false,
    minWidth: androidx.compose.ui.unit.Dp = androidx.compose.ui.unit.Dp.Unspecified,
    /** The name a screen reader says, when the label is a symbol. */
    description: String? = null,
    onClick: () -> Unit,
) {
    val surface = fluentButton(kind, enabled, onClick, selected)
    Box(
        Modifier.focusOutline().then(surface).then(described(description)).widthIn(min = minWidth).fluentButtonPadding().then(if (tag != null) Modifier.testTag(tag) else Modifier),
        contentAlignment = androidx.compose.ui.Alignment.Center,
    ) {
        Label(label, role, fluentLabelColor(kind, enabled), maxLines = 1)
    }
}
