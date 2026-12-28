package org.crosspda.hub.desktop.ui.components

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.lerp
import org.crosspda.hub.desktop.ui.skin.SkinColors
import kotlin.math.pow

// Text contrast for the parts that draw a skin colour on another (WCAG 2:
// 4.5:1 for normal text). Some skin pairs fall short (the Classic accent
// under white text, the Classic today colour as text); these move one of
// the two towards the skin's own text or background colour until the pair
// reads, so no colour is made up here.

/** The minimum contrast for text. */
const val TEXT_CONTRAST = 4.5

private fun luminance(c: Color): Double {
    fun ch(v: Float) = if (v <= 0.03928f) v / 12.92 else ((v + 0.055) / 1.055).pow(2.4)
    return 0.2126 * ch(c.red) + 0.7152 * ch(c.green) + 0.0722 * ch(c.blue)
}

/** The contrast ratio of [a] and [b], 1 to 21. */
fun contrastRatio(a: Color, b: Color): Double {
    val x = luminance(a)
    val y = luminance(b)
    return (maxOf(x, y) + 0.05) / (minOf(x, y) + 0.05)
}

/** What [nudge] was asked: the three colours' packed values. */
private data class NudgeKey(val moving: ULong, val fixed: ULong, val target: ULong)

/** [nudge]'s answers: a few per skin, asked again on every row drawn, so kept. */
private val nudged = java.util.concurrent.ConcurrentHashMap<NudgeKey, Color>()

/** More than any set of skins and Windows accents asks; past it the cache starts again. */
private const val NUDGE_CACHE_MAX = 256

/** [moving] taken towards [target] in steps until it contrasts with [fixed] by [TEXT_CONTRAST] (or reaches it). */
private fun nudge(moving: Color, fixed: Color, target: Color): Color {
    val key = NudgeKey(moving.value, fixed.value, target.value)
    nudged[key]?.let { return it }
    var t = 0f
    var c = moving
    while (contrastRatio(c, fixed) < TEXT_CONTRAST && t < 1f) {
        t = (t + 0.05f).coerceAtMost(1f)
        c = lerp(moving, target, t)
    }
    if (nudged.size >= NUDGE_CACHE_MAX) nudged.clear()
    nudged[key] = c
    return c
}

/** [text] as it is when it reads on [background], else moved towards the skin's text colour. */
fun legibleText(text: Color, background: Color, c: SkinColors): Color = nudge(text, background, c.text)

/**
 * [fill] behind [on] (text or a mark drawn on it), moved towards whichever
 * of the skin's text and background colours sets [on] apart, until [on]
 * reads on it at 4.5:1; unchanged when it already does.
 */
fun legibleFill(fill: Color, on: Color, c: SkinColors): Color {
    val target = if (contrastRatio(on, c.text) > contrastRatio(on, c.background)) c.text else c.background
    return nudge(fill, on, target)
}

/**
 * The fill behind [SkinColors.onAccent] wherever the accent is filled (an
 * accent button, an on chip, a ticked box, a chosen day): the accent, or
 * in a skin whose accent is too light for its white text (Classic Light
 * and Dark) the accent darkened until the text reads.
 */
fun accentFillFor(c: SkinColors): Color = legibleFill(c.accent, c.onAccent, c)
