package org.crosspda.hub.desktop.ui.layouts

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.getValue
import androidx.compose.runtime.setValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.PANE_LINE_WIDTH
import org.crosspda.hub.desktop.ui.components.PaneDivider
import org.crosspda.hub.desktop.ui.skin.LocalSkin

// Layouts (design D4): a screen is a list of panel slots side by side. Adding
// or moving a panel changes the list in one place; panels never position
// themselves. Layouts live in code only; skin files can't change them (D5).

/** The least the filling panel keeps while fixed panes are widened (design D19). */
const val FILL_MIN_WIDTH = 320f

/** One column of a screen: a panel [id], either a fixed width or a share of what is left. */
sealed interface Slot {
    val id: String

    /**
     * A pane [widthDp] wide by default; with [minDp] under [maxDp] the user
     * can resize it between them with its divider ("Resize [label]").
     */
    data class Fixed(
        override val id: String, val widthDp: Float, val minDp: Float = widthDp, val maxDp: Float = widthDp, val label: String = id,
    ) : Slot {
        val resizable: Boolean get() = minDp < maxDp
    }

    data class Fill(override val id: String, val weight: Float = 1f) : Slot
}

/**
 * The fixed panes' widths in [room] dp (the width less the dividers and
 * the filling panel's [FILL_MIN_WIDTH]): [wanted] when they fit, else each
 * shrunk towards its minimum in proportion to what it can give, and at
 * their minimums when even that doesn't fit (the filling panel then gives).
 */
fun fitPanes(panes: List<Slot.Fixed>, wanted: Map<String, Float>, room: Float): Map<String, Float> {
    val total = panes.sumOf { (wanted[it.id] ?: it.widthDp).toDouble() }.toFloat()
    if (total <= room) return panes.associate { it.id to (wanted[it.id] ?: it.widthDp) }
    val slack = panes.sumOf { ((wanted[it.id] ?: it.widthDp) - it.minDp).coerceAtLeast(0f).toDouble() }.toFloat()
    val excess = total - room
    return panes.associate { p ->
        val w = wanted[p.id] ?: p.widthDp
        val give = (w - p.minDp).coerceAtLeast(0f)
        p.id to if (slack <= excess) p.minDp.coerceAtMost(w) else w - give * excess / slack
    }
}

/**
 * Lays out [slots] left to right, drawing each with [panel], with a line
 * between neighbours. A resizable fixed pane's line is its [PaneDivider]
 * (on the side towards the filling panel): its width starts from [widths]
 * (saved; else the default), clamped to its limits and to what leaves the
 * filling panel [FILL_MIN_WIDTH]; a width the user picks goes to
 * [onWidth], null when they reset it to the default. Slots whose [visible]
 * is false are left out.
 */
@Composable
fun Columns(
    slots: List<Slot>, modifier: Modifier = Modifier, visible: (String) -> Boolean = { true },
    widths: Map<String, Float> = emptyMap(), onWidth: (String, Float?) -> Unit = { _, _ -> },
    panel: @Composable (String) -> Unit,
) {
    val c = LocalSkin.current.colors
    val shown = slots.filter { visible(it.id) }
    // This window's picks and drags, over the saved widths.
    val chosen = remember { mutableStateMapOf<String, Float>() }
    // The width this row has, from its last layout (not a BoxWithConstraints: its subcomposed panels would come
    // after the window's first focus requests). Until it is known the wanted widths are used as they are.
    var known by remember { mutableStateOf(Float.NaN) }
    val density = LocalDensity.current
    Box(modifier.fillMaxSize().onSizeChanged { known = with(density) { it.width.toDp().value } }) {
        val fixed = shown.filterIsInstance<Slot.Fixed>()
        val fillAt = shown.indexOfFirst { it is Slot.Fill }
        val room = if (known.isNaN()) Float.MAX_VALUE / 4 else known - (shown.size - 1).coerceAtLeast(0) * PANE_LINE_WIDTH - (if (fillAt >= 0) FILL_MIN_WIDTH else 0f)
        val wanted = fixed.associate { it.id to (chosen[it.id] ?: widths[it.id] ?: it.widthDp).coerceIn(it.minDp, it.maxDp) }
        val fitted = fitPanes(fixed, wanted, room)
        val spare = room - fitted.values.sum()
        Row(Modifier.fillMaxSize()) {
            shown.forEachIndexed { i, slot ->
                if (i > 0) {
                    val before = shown[i - 1]
                    // The fixed pane on the filling panel's far side owns the line.
                    val owner = when {
                        before is Slot.Fixed && (fillAt < 0 || i - 1 < fillAt) -> before
                        slot is Slot.Fixed && fillAt in 0 until i -> slot
                        else -> null
                    }
                    // Keyed by its neighbours: a line's hover and drag never pass to another.
                    key("line", before.id, slot.id) {
                        if (owner != null && owner.resizable) {
                            val w = fitted.getValue(owner.id)
                            PaneDivider(
                                owner.label, "divider-${owner.id}", w, owner.minDp,
                                (w + spare).coerceAtMost(owner.maxDp), if (owner === before) 1 else -1,
                                onLive = { chosen[owner.id] = it },
                                onDone = { chosen[owner.id] = it; onWidth(owner.id, it) },
                                // The default, fitted to the window like any width, and nothing saved.
                                onReset = { chosen[owner.id] = owner.widthDp; onWidth(owner.id, null) },
                            )
                        } else {
                            Box(Modifier.width(PANE_LINE_WIDTH.dp).fillMaxHeight().background(c.divider))
                        }
                    }
                }
                val m = when (slot) {
                    is Slot.Fixed -> Modifier.width(fitted.getValue(slot.id).dp).fillMaxHeight()
                    is Slot.Fill -> Modifier.weight(slot.weight).fillMaxHeight()
                }
                // Keyed by panel: a panel's state goes with it when a screen changes.
                key(slot.id) { Box(m) { panel(slot.id) } }
            }
        }
    }
}
