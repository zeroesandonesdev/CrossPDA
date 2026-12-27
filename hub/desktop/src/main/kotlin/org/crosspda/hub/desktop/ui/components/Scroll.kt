package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.ScrollState
import androidx.compose.foundation.ScrollbarStyle
import androidx.compose.foundation.VerticalScrollbar
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.rememberScrollbarAdapter
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.v2.ScrollbarAdapter
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.onPointerEvent
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin

// Scrolling panes with a scrollbar while their content doesn't fit (design
// D17, task 14.2). Classic: a plain bar beside the content. Fluent: a thin
// line over the content's edge that widens when the pointer comes near.

/** Classic bar width, and the Fluent line's width at rest and near the pointer. */
private val CLASSIC_BAR = 8.dp
private val FLUENT_THIN = 2.dp
private val FLUENT_WIDE = 6.dp

/**
 * A column that scrolls with [state]. [modifier] places and sizes the pane
 * (what came before `verticalScroll`); [contentModifier] goes on the
 * scrolled column (padding, tags: what came after it). The scrollbar is
 * tagged [scrollbarTag] when given.
 */
@Composable
fun ScrollPane(
    modifier: Modifier = Modifier,
    state: ScrollState = rememberScrollState(),
    contentModifier: Modifier = Modifier,
    verticalArrangement: Arrangement.Vertical = Arrangement.Top,
    horizontalAlignment: Alignment.Horizontal = Alignment.Start,
    scrollbarTag: String? = null,
    content: @Composable ColumnScope.() -> Unit,
) {
    ScrollFrame(rememberScrollbarAdapter(state), modifier, scrollbarTag) { gutter ->
        Column(Modifier.verticalScroll(state).then(gutter).then(contentModifier), verticalArrangement, horizontalAlignment, content)
    }
}

/**
 * A scrollbar for a lazy list: [content] is the list, given the modifier to
 * add to it (room for the Classic bar while it shows).
 */
@Composable
fun LazyScrollPane(state: LazyListState, modifier: Modifier = Modifier, scrollbarTag: String? = null, content: @Composable (gutter: Modifier) -> Unit) {
    ScrollFrame(rememberScrollbarAdapter(state), modifier, scrollbarTag, content)
}

/** Room for the Classic bar while [state]'s list shows it, so a header above the list lines up with its rows. */
@Composable
fun scrollGutter(state: LazyListState): Modifier {
    val adapter = rememberScrollbarAdapter(state)
    // derivedStateOf: a lazy list's sizes change on every scroll frame; only a show/hide change recomposes.
    val needed by remember(adapter) { derivedStateOf { scrollbarNeeded(adapter) } }
    return if (!LocalSkin.current.fluent && needed) Modifier.padding(end = CLASSIC_BAR) else Modifier
}

/** True while [adapter]'s content is taller than its viewport. */
internal fun scrollbarNeeded(adapter: ScrollbarAdapter): Boolean = adapter.contentSize > adapter.viewportSize + 0.5

@OptIn(ExperimentalComposeUiApi::class)
@Composable
private fun ScrollFrame(adapter: ScrollbarAdapter, modifier: Modifier, tag: String?, content: @Composable (gutter: Modifier) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val visible by remember(adapter) { derivedStateOf { scrollbarNeeded(adapter) } }
    val fluent = skin.fluent
    // Fluent: whether the pointer is within reach of the line (seen without taking any event).
    var near by remember { mutableStateOf(false) }
    var width by remember { mutableStateOf(0) }
    val reach = with(LocalDensity.current) { (skin.metrics.lDp + skin.metrics.xsDp).toPx() }
    val watch = if (fluent && visible) {
        Modifier.onSizeChanged { width = it.width }
            .onPointerEvent(PointerEventType.Move) { e -> near = e.changes.first().position.x >= width - reach }
            .onPointerEvent(PointerEventType.Exit) { near = false }
    } else {
        Modifier
    }
    // The pane's own size rules reach the content, as when the content held them itself.
    Box(modifier.then(watch), propagateMinConstraints = true) {
        content(if (visible && !fluent) Modifier.padding(end = CLASSIC_BAR) else Modifier)
        if (visible) {
            val thickness: Dp = if (!fluent) CLASSIC_BAR else if (near) FLUENT_WIDE else FLUENT_THIN
            val style = ScrollbarStyle(
                minimalHeight = skin.metrics.xlDp,
                thickness = thickness,
                shape = if (fluent) RoundedCornerShape(50) else RectangleShape,
                hoverDurationMillis = if (fluent) 150 else 0,
                unhoverColor = if (fluent) c.secondary.copy(alpha = 0.6f) else c.faint,
                hoverColor = c.secondary,
            )
            // Sized to the pane without changing it; nothing here takes clicks except the bar itself.
            Box(Modifier.matchParentSize()) {
                VerticalScrollbar(
                    adapter,
                    Modifier.align(Alignment.TopEnd).fillMaxHeight().padding(end = if (fluent) skin.metrics.xsDp / 2 else 0.dp)
                        .width(thickness).then(if (tag != null) Modifier.testTag(tag) else Modifier),
                    style = style,
                )
            }
        }
    }
}
