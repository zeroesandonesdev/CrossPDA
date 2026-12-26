package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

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
    Box(
        Modifier.border(1.dp, skin.colors.secondary).clickable(onClick = onClick)
            .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp + skin.metrics.xsDp),
    ) {
        Label(label)
    }
}
