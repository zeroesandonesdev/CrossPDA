package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.hoverable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.layout.SubcomposeLayout
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// The parts of a compact strip of controls (the Notes info strip, design
// D9): a thin divider between its groups, a row that wraps to a few lines
// and then says how many more it holds, and a flyout with menu rows under
// one of its chips.

/** A thin upright line between a strip's groups (20 dp high, the divider colour). */
@Composable
fun StripDivider() {
    val c = LocalSkin.current.colors
    Box(Modifier.padding(horizontal = 2.dp).width(1.dp).height(20.dp).background(c.divider))
}

/**
 * One item of a [WrapRow]; a [collapsible] one may be left out for "+n
 * more" (the add buttons never are); a [divider] isn't drawn at either end
 * of a line.
 */
class WrapItem(val collapsible: Boolean = true, val divider: Boolean = false, val content: @Composable () -> Unit)

/**
 * [items] side by side, wrapping onto new lines; past [maxLines] lines
 * collapsible items are left out from the end and [more] (given how many)
 * ends the last line in their place. [trailing] sits at the right of the
 * first line, which is shorter by its width. Items keep their order; a
 * line's items are centred on it. Left-out items are measured but not
 * composed where tests and screen readers can see them.
 */
@Composable
fun WrapRow(
    items: List<WrapItem>,
    maxLines: Int,
    modifier: Modifier = Modifier,
    gap: Dp = LocalSkin.current.metrics.sDp,
    trailing: @Composable () -> Unit = {},
    more: @Composable (hidden: Int) -> Unit,
) {
    SubcomposeLayout(modifier) { c ->
        val width = if (c.hasBoundedWidth) c.maxWidth else Int.MAX_VALUE
        val g = gap.roundToPx()
        val loose = Constraints(maxWidth = width)
        val end1 = subcompose("trailing", trailing).firstOrNull()?.measure(loose)
        val firstWidth = if (end1 == null || end1.width == 0) width else (width - end1.width - g).coerceAtLeast(0)
        // Sizes first, from copies with no semantics; only the items shown are composed for real.
        val sizes = items.mapIndexed { i, item ->
            subcompose("size-$i") { Box(Modifier.clearAndSetSemantics {}) { item.content() } }.first().measure(loose).let { it.width to it.height }
        }

        /**
         * Lines of the [shown] items' indexes, laid out greedily, with an end
         * of [endWidth] (0: none) after them. A divider counts only between
         * two items on its line, as it is drawn only there.
         */
        fun lines(shown: List<Int>, endWidth: Int): List<List<Int>> {
            val out = mutableListOf(mutableListOf<Int>())
            var x = 0
            var drawn = false
            var pending = 0
            fun room() = if (out.size == 1) firstWidth else width
            for (i in shown) {
                val w = sizes[i].first
                if (items[i].divider) {
                    out.last() += i
                    if (drawn) pending += g + w
                    continue
                }
                if (drawn && x + pending + g + w > room()) {
                    out += mutableListOf<Int>()
                    x = 0
                    pending = 0
                    drawn = false
                }
                x += pending + (if (drawn) g else 0) + w
                pending = 0
                drawn = true
                out.last() += i
            }
            if (endWidth > 0 && drawn && x + pending + g + endWidth > room()) out += mutableListOf<Int>()
            return out
        }

        val shown = items.indices.toMutableList()
        var endSize: Pair<Int, Int>? = null
        if (lines(shown, 0).size > maxLines) {
            // "+n more", sized for the most it could say.
            val probe = subcompose("probe") { Box(Modifier.clearAndSetSemantics {}) { more(items.size) } }.first().measure(loose)
            while (lines(shown, probe.width).size > maxLines) {
                val drop = shown.lastOrNull { items[it].collapsible } ?: break
                shown.remove(drop)
            }
            endSize = probe.width to probe.height
        }
        val hidden = items.size - shown.size
        val placeables = shown.associateWith { i -> subcompose("item-$i", items[i].content).first().measure(loose) }
        val end = if (hidden > 0) subcompose("more") { more(hidden) }.first().measure(loose) else null
        val rows = lines(shown, if (end != null) (endSize?.first ?: end.width) else 0)
        val heights = rows.mapIndexed { r, row ->
            var h = row.maxOfOrNull { placeables.getValue(it).height } ?: 0
            if (end != null && r == rows.lastIndex) h = maxOf(h, end.height)
            if (end1 != null && r == 0) h = maxOf(h, end1.height)
            h
        }
        val total = heights.sum() + g * (heights.size - 1).coerceAtLeast(0)
        val used = rows.maxOfOrNull { row -> row.sumOf { placeables.getValue(it).width } + g * (row.size - 1).coerceAtLeast(0) } ?: 0
        layout(if (c.hasBoundedWidth) c.maxWidth else used, total) {
            if (end1 != null) end1.place(width.coerceAtMost(c.maxWidth) - end1.width, (heights[0] - end1.height) / 2)
            var y = 0
            for ((r, row) in rows.withIndex()) {
                var x = 0
                for ((k, i) in row.withIndex()) {
                    val p = placeables.getValue(i)
                    if (items[i].divider) {
                        // Only between two items of its line (or before "+n more").
                        val before = row.subList(0, k).any { !items[it].divider }
                        val after = row.subList(k + 1, row.size).any { !items[it].divider } || (end != null && r == rows.lastIndex)
                        if (!before || !after) continue
                    }
                    p.place(x, y + (heights[r] - p.height) / 2)
                    x += p.width + g
                }
                if (end != null && r == rows.lastIndex) end.place(x, y + (heights[r] - end.height) / 2)
                y += heights[r] + g
            }
        }
    }
}

/**
 * A panel under the box it is called in, as a dropdown's list: a press
 * outside or Escape closes it ([onClose]). Tagged [tag]; [width] at least;
 * [name] is what a screen reader says on reaching it.
 */
@Composable
fun BoxScope.Flyout(tag: String, onClose: () -> Unit, width: Dp = 220.dp, name: String? = null, content: @Composable ColumnScope.() -> Unit) {
    FieldPopup(tag, onClose, name = name) {
        androidx.compose.foundation.layout.Column(Modifier.widthIn(min = width)) { content() }
    }
}

/**
 * One row of a flyout's menu, tagged [tag]: [label], indented by [indent]
 * levels, with a tick when [chosen] (a radio button to screen readers then).
 */
@Composable
fun MenuRow(label: String, tag: String, enabled: Boolean = true, chosen: Boolean? = null, indent: Int = 0, onClick: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    Row(
        Modifier.focusOutline().then(menuItem(enabled, highlighted = hovered, keyboard = false, onClick = onClick)).hoverable(source)
            .semantics { if (chosen != null) { role = Role.RadioButton; selected = chosen } else role = Role.Button }
            .testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Spacer(Modifier.width((indent * 12).dp))
        if (chosen != null) Label(if (chosen) "\u2713" else "", TextRole.Detail, c.text, modifier = Modifier.width(18.dp))
        Label(label, TextRole.Detail, if (enabled) c.text else c.faint, bold = chosen == true, maxLines = 1)
    }
}
