package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.awaitHorizontalTouchSlopOrCancellation
import androidx.compose.foundation.gestures.horizontalDrag
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.positionInWindow
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.hoverable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.requiredWidth
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.PointerIcon
import androidx.compose.ui.input.pointer.pointerHoverIcon
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.ProgressBarRangeInfo
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.progressBarRangeInfo
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.setProgress
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.dp
import androidx.compose.ui.zIndex
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import kotlin.math.roundToInt

// The line between two panes that resizes the fixed one (design D19): drag
// it, double-click it for the default width, or Tab to it and use the keys.

/** The line's width. */
const val PANE_LINE_WIDTH = 1f

/** The width the pointer can grab it in, over the panes on both sides. */
private const val PANE_GRAB_WIDTH = 8f

/** How far Left and Right move it. */
const val PANE_KEY_STEP = 16f

/** The left-right resize cursor. */
private val RESIZE_CURSOR = PointerIcon(java.awt.Cursor(java.awt.Cursor.E_RESIZE_CURSOR))

/**
 * A pane divider tagged [tag] for the pane named [label], [width] dp wide
 * now, between [min] and [max] (the most it can take, the filling panel's
 * share kept). [widens] is +1 when the pane is left of the divider
 * (dragging right widens it), -1 when right of it. [onLive] hears each
 * width while dragging, [onDone] the width to keep (drag end, a key);
 * a double-click or Home calls [onReset] (the default width, not saved).
 * The grab area lies over the line and the right-hand neighbour's edge.
 * To screen readers it is a slider "Resize <label>" with the width as its
 * value.
 */
@Composable
fun PaneDivider(
    label: String, tag: String, width: Float, min: Float, max: Float, widens: Int,
    onLive: (Float) -> Unit, onDone: (Float) -> Unit, onReset: () -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    var dragging by remember { mutableStateOf(false) }
    var at by remember { mutableStateOf(0f) }
    val now by rememberUpdatedState(width)
    val top by rememberUpdatedState(max)
    val live by rememberUpdatedState(onLive)
    val done by rememberUpdatedState(onDone)
    val reset by rememberUpdatedState(onReset)
    fun clamp(w: Float) = w.coerceIn(min, top.coerceAtLeast(min))
    val active = hovered || dragging
    // Native shows the accent while it is grabbed; Classic the secondary colour.
    val line = when {
        !active -> c.divider
        skin.fluent -> c.accent
        else -> c.secondary
    }
    Box(Modifier.width(PANE_LINE_WIDTH.dp).fillMaxHeight().zIndex(1f).background(line), contentAlignment = Alignment.Center) {
        Box(
            // Over the line and the right-hand pane's edge only: the left-hand pane's scrollbar is at its right edge.
            Modifier.offset(x = ((PANE_GRAB_WIDTH - PANE_LINE_WIDTH) / 2).dp).requiredWidth(PANE_GRAB_WIDTH.dp).fillMaxHeight()
                .pointerHoverIcon(RESIZE_CURSOR)
                .hoverable(source)
                .pointerInput(Unit) { detectTapGestures(onDoubleTap = { reset() }) }
                // Where the grab area is in the window: it moves with the pane, so the drag is measured in the window.
                .onGloballyPositioned { at = it.positionInWindow().x }
                .pointerInput(widens, min) {
                    awaitEachGesture {
                        val down = awaitFirstDown(requireUnconsumed = false)
                        val from = down.position.x + at
                        val start = now
                        var last = start
                        fun follow(x: Float) {
                            last = (start + widens * (x + at - from) / density).coerceIn(min, top.coerceAtLeast(min))
                            live(last)
                        }
                        val first = awaitHorizontalTouchSlopOrCancellation(down.id) { change, _ ->
                            change.consume()
                            follow(change.position.x)
                        } ?: return@awaitEachGesture
                        dragging = true
                        horizontalDrag(first.id) { change ->
                            change.consume()
                            follow(change.position.x)
                        }
                        dragging = false
                        // The last width shown, which may not be composed yet.
                        done(last)
                    }
                }
                .focusOutline()
                .onKeyEvent { e ->
                    if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                    when (e.key) {
                        Key.DirectionLeft -> { done(clamp(now - widens * PANE_KEY_STEP)); true }
                        Key.DirectionRight -> { done(clamp(now + widens * PANE_KEY_STEP)); true }
                        Key.MoveHome -> { reset(); true }
                        else -> false
                    }
                }
                .focusable()
                .semantics {
                    contentDescription = "Resize $label"
                    stateDescription = "${width.roundToInt()} dp"
                    progressBarRangeInfo = ProgressBarRangeInfo(width, min..max.coerceAtLeast(min))
                    setProgress { v -> done(clamp(v)); true }
                }
                .testTag(tag),
        )
    }
}
