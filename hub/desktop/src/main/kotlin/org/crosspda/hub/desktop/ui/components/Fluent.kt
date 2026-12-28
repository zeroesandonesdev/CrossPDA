package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.hoverable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.SkinStyle
import org.crosspda.hub.desktop.ui.skin.TextRole

// The Fluent style's shared drawing (design D17): rounded surfaces, hover and
// pressed fills, the accent bar of a selected row and the focused text box's
// accent line. Classic components never call these, so they draw as before.

/** True when the skin draws its controls in the Windows 11 style. */
val Skin.fluent: Boolean get() = style == SkinStyle.Fluent

/** How strongly a hovered or pressed control is tinted with the text colour (WinUI's subtle fills). */
internal const val HOVER_TINT = 0.05f
internal const val PRESSED_TINT = 0.09f

/** What a Fluent button looks like. */
enum class ButtonKind {
    /** A bordered button on the control fill. */
    Standard,
    /** The accent-filled button (OK, Save). */
    Accent,
    /** No fill or border until hovered (toolbar buttons). */
    Subtle,
}

/**
 * A Fluent control's look: rounded, filled by [kind], tinted while [source]
 * reports hover or press. [selected] keeps it tinted (a chosen option). The
 * caller adds the click handling, reporting to [source].
 */
@Composable
internal fun fluentSurface(kind: ButtonKind, enabled: Boolean, source: MutableInteractionSource, selected: Boolean = false): Modifier {
    val skin = LocalSkin.current
    val c = skin.colors
    val hovered by source.collectIsHoveredAsState()
    val pressed by source.collectIsPressedAsState()
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp)
    val base = when (kind) {
        ButtonKind.Accent -> if (enabled) accentFillFor(c) else c.divider
        ButtonKind.Standard -> if (selected) c.selected else c.background
        ButtonKind.Subtle -> if (selected) c.text.copy(alpha = PRESSED_TINT) else Color.Transparent
    }
    // On the accent fill the tint lightens (WinUI's accent hover); elsewhere it darkens in light, lightens in dark.
    val ink = if (kind == ButtonKind.Accent) c.background else c.text
    val tint = when {
        !enabled -> Color.Transparent
        pressed -> ink.copy(alpha = PRESSED_TINT * 2)
        hovered -> ink.copy(alpha = if (kind == ButtonKind.Accent) HOVER_TINT * 2 else HOVER_TINT)
        else -> Color.Transparent
    }
    return Modifier.clip(shape).background(base).background(tint)
        .then(if (kind == ButtonKind.Standard) Modifier.border(1.dp, c.divider, shape) else Modifier)
        .hoverable(source, enabled)
}

/** A Fluent button: [fluentSurface] at least a row high, clickable. */
@Composable
internal fun fluentButton(kind: ButtonKind, enabled: Boolean, onClick: () -> Unit, selected: Boolean = false, role: Role = Role.Button): Modifier {
    val source = remember { MutableInteractionSource() }
    return Modifier.heightIn(min = LocalSkin.current.metrics.rowHeightDp).then(fluentSurface(kind, enabled, source, selected))
        .clickable(source, indication = null, enabled = enabled, role = role, onClick = onClick)
}

/** The colour of a Fluent button's label. */
@Composable
internal fun fluentLabelColor(kind: ButtonKind, enabled: Boolean): Color {
    val c = LocalSkin.current.colors
    return when {
        kind == ButtonKind.Accent -> if (enabled) c.onAccent else c.faint
        !enabled -> c.faint
        else -> c.text
    }
}

/** The Fluent button's inner padding. */
@Composable
internal fun Modifier.fluentButtonPadding(): Modifier {
    val m = LocalSkin.current.metrics
    return padding(horizontal = m.lDp, vertical = m.sDp)
}

/**
 * A list row's background: the selected colour, and in the Fluent style a
 * hover tint and a short accent bar at the start of a selected row. Classic
 * is the plain background the rows always had.
 */
@Composable
fun rowSurface(selected: Boolean): Modifier {
    val skin = LocalSkin.current
    val c = skin.colors
    if (!skin.fluent) return Modifier.background(if (selected) c.selected else Color.Transparent)
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    val bar = c.accent
    val barWidth = 3.dp
    val barHeight = skin.metrics.xlDp
    return Modifier.hoverable(source)
        .background(if (selected) c.selected else Color.Transparent)
        // No hover tint on the selected row: faint text there would drop below 4.5:1.
        .background(if (hovered && !selected) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
        .drawWithContent {
            drawContent()
            if (selected) {
                val w = barWidth.toPx()
                val h = minOf(barHeight.toPx(), size.height)
                drawRoundRect(bar, Offset(0f, (size.height - h) / 2), Size(w, h), CornerRadius(w / 2))
            }
        }
}

/**
 * The Fluent tick box square: the accent colour with a white tick when
 * [checked], else an outlined box; tinted while [source] reports hover.
 */
@Composable
internal fun FluentCheckMark(checked: Boolean, enabled: Boolean, source: MutableInteractionSource, modifier: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    val hovered by source.collectIsHoveredAsState()
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp)
    val fill = when {
        checked -> if (enabled) accentFillFor(c) else c.faint
        else -> c.background
    }
    Box(
        modifier.size(skin.metrics.iconSizeDp * 1.25f).clip(shape).background(fill)
            .background(if (hovered && enabled) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
            .then(if (checked) Modifier else Modifier.border(1.dp, if (enabled) c.secondary else c.faint, shape)),
        contentAlignment = Alignment.Center,
    ) {
        if (checked) Label("\u2713", TextRole.Caption, c.onAccent, bold = true)
    }
}

/** The Fluent radio circle: an accent ring around a light dot when [on], else an outlined circle. */
@Composable
internal fun FluentRadioMark(on: Boolean, source: MutableInteractionSource) {
    val skin = LocalSkin.current
    val c = skin.colors
    val hovered by source.collectIsHoveredAsState()
    val size = skin.metrics.iconSizeDp * 1.25f
    Box(
        Modifier.size(size).clip(CircleShape).background(if (on) accentFillFor(c) else c.background)
            .background(if (hovered) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
            .then(if (on) Modifier else Modifier.border(1.dp, c.secondary, CircleShape)),
        contentAlignment = Alignment.Center,
    ) {
        if (on) Box(Modifier.size(size * 0.4f).background(c.onAccent, CircleShape))
    }
}
