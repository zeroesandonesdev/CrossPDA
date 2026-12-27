package org.crosspda.hub.desktop.ui.skin.windows

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.graphics.luminance
import org.crosspda.hub.desktop.ui.skin.SkinColors

// The Windows accent colour in the Native skin (design D17). Pure maths, so it
// is tested on Linux; WindowsReader supplies the registry values on Windows.

/** Windows' seven accent shades, as WinUI's SystemAccentColorLight3 .. Dark3. */
data class AccentPalette(
    val light3: Color, val light2: Color, val light1: Color, val base: Color,
    val dark1: Color, val dark2: Color, val dark3: Color,
)

/** Bytes per colour in `AccentPalette`: red, green, blue, unused. */
private const val PALETTE_STRIDE = 4

/**
 * The palette in the `Explorer\Accent\AccentPalette` value: eight RGBx
 * colours, light to dark (the eighth is unused). Null when it is too short.
 */
fun parseAccentPalette(bytes: ByteArray?): AccentPalette? {
    if (bytes == null || bytes.size < PALETTE_STRIDE * 7) return null
    fun at(i: Int): Color {
        val o = i * PALETTE_STRIDE
        return Color(bytes[o].toInt() and 0xFF, bytes[o + 1].toInt() and 0xFF, bytes[o + 2].toInt() and 0xFF)
    }
    return AccentPalette(at(0), at(1), at(2), at(3), at(4), at(5), at(6))
}

/** A colour in the `DWM\AccentColor` layout, 0xAABBGGRR; alpha is ignored. */
fun abgrColor(value: Int): Color = Color(value and 0xFF, (value shr 8) and 0xFF, (value shr 16) and 0xFF)

// Lightness steps (HSL, 0..1) of Windows' default blue palette around its
// base, #0078D4: Light3 #99EBFF .. Dark3 #001A68.
private val SHADE_STEPS = floatArrayOf(0.384f, 0.234f, 0.07f, 0f, -0.056f, -0.13f, -0.216f)

/** Seven shades worked out from one accent colour, when Windows gives only that. */
fun shadesOf(base: Color): AccentPalette {
    val (h, s, l) = toHsl(base)
    val c = SHADE_STEPS.map { if (it == 0f) base else fromHsl(h, s, (l + it).coerceIn(0.02f, 0.98f)) }
    return AccentPalette(c[0], c[1], c[2], c[3], c[4], c[5], c[6])
}

/** The palette from the registry values: the full palette, else shades of the single colour, else null. */
fun accentFrom(palette: ByteArray?, accentColor: Int?): AccentPalette? =
    parseAccentPalette(palette) ?: accentColor?.let { shadesOf(abgrColor(it)) }

/** Least contrast for text (WCAG AA). */
private const val TEXT_CONTRAST = 4.5

/** Contrast ratio of two colours (WCAG). */
fun contrast(a: Color, b: Color): Double {
    val la = a.luminance().toDouble()
    val lb = b.luminance().toDouble()
    return (maxOf(la, lb) + 0.05) / (minOf(la, lb) + 0.05)
}

/**
 * [colors] with the accent roles taken from [p] (WinUI's mapping: the fill is
 * Dark1 in light and Light2 in dark, accent text Dark2 or Light3). Tints for
 * selection and events come from the accent, and are weakened until every
 * text colour on them still has 4.5:1; a link that would fall short keeps the
 * skin's own.
 */
fun withAccent(colors: SkinColors, p: AccentPalette, dark: Boolean): SkinColors {
    val fill = if (dark) p.light2 else p.dark1
    val text = if (dark) p.light3 else p.dark2
    val tintFrom = if (dark) p.base else p.dark1
    val back = colors.background
    val readers = listOf(colors.text, colors.secondary, colors.faint)
    fun tint(alpha: Float): Color {
        var a = alpha
        while (a > 0f) {
            val c = tintFrom.copy(alpha = a).compositeOver(back)
            if (readers.all { contrast(it, c) >= TEXT_CONTRAST }) return c
            a -= 0.01f
        }
        return back
    }
    val onFill = if (contrast(Color.White, fill) >= contrast(Color.Black, fill)) Color.White else Color.Black
    val selected = tint(if (dark) 0.2f else 0.12f)
    return colors.copy(
        accent = fill,
        onAccent = onFill,
        link = if (contrast(text, back) >= TEXT_CONTRAST) text else colors.link,
        railSelected = fill,
        eventLine = fill,
        selected = selected,
        event = selected,
        accentSoft = tint(if (dark) 0.16f else 0.08f),
    )
}

private fun toHsl(c: Color): Triple<Float, Float, Float> {
    val r = c.red
    val g = c.green
    val b = c.blue
    val max = maxOf(r, g, b)
    val min = minOf(r, g, b)
    val l = (max + min) / 2
    if (max == min) return Triple(0f, 0f, l)
    val d = max - min
    val s = if (l > 0.5f) d / (2 - max - min) else d / (max + min)
    val h = when (max) {
        r -> ((g - b) / d + (if (g < b) 6 else 0)) / 6
        g -> ((b - r) / d + 2) / 6
        else -> ((r - g) / d + 4) / 6
    }
    return Triple(h, s, l)
}

private fun fromHsl(h: Float, s: Float, l: Float): Color {
    if (s == 0f) return Color(l, l, l)
    val q = if (l < 0.5f) l * (1 + s) else l + s - l * s
    val p = 2 * l - q
    fun part(t0: Float): Float {
        var t = t0
        if (t < 0) t += 1
        if (t > 1) t -= 1
        return when {
            t < 1f / 6 -> p + (q - p) * 6 * t
            t < 1f / 2 -> q
            t < 2f / 3 -> p + (q - p) * (2f / 3 - t) * 6
            else -> p
        }
    }
    return Color(part(h + 1f / 3), part(h), part(h - 1f / 3))
}
