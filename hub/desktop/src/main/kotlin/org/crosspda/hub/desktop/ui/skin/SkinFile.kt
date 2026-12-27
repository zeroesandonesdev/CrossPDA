package org.crosspda.hub.desktop.ui.skin

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import org.crosspda.hub.desktop.ui.skin.windows.SystemLook
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.doubleOrNull

// The skin.json format (design D5): a base skin plus only the values that
// change. Look only: colours, text sizes, metrics, a font and icons; never
// layout. Unknown keys and bad values are skipped with a warning, so one typo
// costs one value, not the whole skin.

/** Most bytes read from a skin.json. */
const val SKIN_JSON_LIMIT = 64 * 1024

enum class SkinBase { Light, Dark, System, Native }

/** A parsed skin.json. */
data class SkinSpec(
    val displayName: String?,
    val base: SkinBase,
    /** How controls are drawn; null keeps the base's. */
    val style: SkinStyle?,
    val colors: Map<String, Color>,
    val darkColors: Map<String, Color>,
    val text: Map<String, Float>,
    val metrics: Map<String, Float>,
    /** A font file in the skin folder, already checked to be a plain file name. */
    val fontFile: String?,
    val warnings: List<String>,
)

class SkinFileException(message: String) : Exception(message)

/** Colour keys a skin can set: the [SkinColors] property names. */
val COLOR_KEYS = listOf(
    "background", "sidebar", "selected", "text", "secondary", "faint", "divider", "scrim", "link", "canvas", "accent",
    "onAccent", "accentSoft", "header", "rail", "railText", "railSelected", "event", "eventLine", "today", "badge",
)

/** Text size keys: the [SkinType] property names, in sp. */
val TEXT_KEYS = listOf("caption", "small", "detail", "body", "heading", "title", "editorTitle", "editor", "display")

/** Metric keys with their allowed range in dp. */
val METRIC_RANGES: Map<String, ClosedFloatingPointRange<Float>> = mapOf(
    "xs" to 0f..40f, "s" to 0f..40f, "m" to 0f..60f, "l" to 0f..80f, "xl" to 0f..100f,
    "cornerSmall" to 0f..30f, "cornerLarge" to 0f..40f,
    "rowHeight" to 16f..80f, "iconSize" to 10f..48f, "railWidth" to 40f..200f,
)

private val TEXT_RANGE = 8f..64f
private val PLAIN_FILE = Regex("[A-Za-z0-9][A-Za-z0-9 _.-]{0,79}")
private val FONT_FILE = Regex("(?i).+\\.(ttf|otf)")
private val SKIN_FOLDER = Regex("[A-Za-z0-9][A-Za-z0-9 _.-]{0,39}")

/** A skin folder name: letters, digits, space, `_ . -`, at most 40, not starting with a dot. */
fun isSkinFolderName(name: String): Boolean = SKIN_FOLDER.matches(name) && ".." !in name

/** A file name inside a skin folder: no folders, no `..`. */
fun isPlainFileName(name: String): Boolean = PLAIN_FILE.matches(name) && ".." !in name

/** `#RRGGBB` or `#AARRGGBB`; null otherwise. */
fun parseColor(s: String): Color? {
    if (!s.startsWith("#")) return null
    val hex = s.substring(1)
    if ((hex.length != 6 && hex.length != 8) || !hex.all { it in '0'..'9' || it in 'a'..'f' || it in 'A'..'F' }) return null
    val v = hex.toLong(16)
    return Color(if (hex.length == 6) 0xFF000000L or v else v)
}

private val json = Json { isLenient = false }

/** Parses skin.json text. Throws [SkinFileException] if it isn't a JSON object; skips bad values. */
fun parseSkinJson(text: String): SkinSpec {
    val root = try {
        json.parseToJsonElement(text) as? JsonObject ?: throw SkinFileException("skin.json is not a JSON object")
    } catch (e: SkinFileException) {
        throw e
    } catch (e: Exception) {
        throw SkinFileException("skin.json is not valid JSON")
    }
    val warnings = mutableListOf<String>()
    fun str(key: String): String? = (root[key] as? JsonPrimitive)?.takeIf { it.isString }?.content

    val base = when (val b = str("base")) {
        null, "light" -> SkinBase.Light
        "dark" -> SkinBase.Dark
        "system" -> SkinBase.System
        "native" -> SkinBase.Native
        else -> SkinBase.Light.also { warnings += "base \"$b\" is not light, dark, system or native; using light" }
    }

    val style = when (val v = root["style"]) {
        null -> null
        else -> when ((v as? JsonPrimitive)?.takeIf { it.isString }?.content) {
            "classic" -> SkinStyle.Classic
            "fluent" -> SkinStyle.Fluent
            else -> null.also { warnings += "style $v is not classic or fluent; using the base's" }
        }
    }

    fun colors(key: String): Map<String, Color> {
        val obj = root[key] ?: return emptyMap()
        if (obj !is JsonObject) return emptyMap<String, Color>().also { warnings += "$key is not an object" }
        val out = LinkedHashMap<String, Color>()
        for ((k, v) in obj) {
            val c = (v as? JsonPrimitive)?.takeIf { it.isString }?.content?.let(::parseColor)
            when {
                k !in COLOR_KEYS -> warnings += "$key.$k is not a colour this app uses"
                c == null -> warnings += "$key.$k is not a #RRGGBB or #AARRGGBB colour"
                else -> out[k] = c
            }
        }
        return out
    }

    fun numbers(key: String, ranges: Map<String, ClosedFloatingPointRange<Float>>): Map<String, Float> {
        val obj = root[key] ?: return emptyMap()
        if (obj !is JsonObject) return emptyMap<String, Float>().also { warnings += "$key is not an object" }
        val out = LinkedHashMap<String, Float>()
        for ((k, v) in obj) {
            val range = ranges[k]
            val n = (v as? JsonPrimitive)?.takeIf { !it.isString }?.doubleOrNull?.toFloat()
            when {
                range == null -> warnings += "$key.$k is not a value this app uses"
                n == null || n.isNaN() -> warnings += "$key.$k is not a number"
                n !in range -> warnings += "$key.$k must be between ${range.start.toInt()} and ${range.endInclusive.toInt()}"
                else -> out[k] = n
            }
        }
        return out
    }

    val font = str("font")?.let { f ->
        if (isPlainFileName(f) && FONT_FILE.matches(f)) f else null.also { warnings += "font \"$f\" must be a .ttf or .otf file in the skin's folder" }
    }
    val known = setOf("name", "base", "style", "colors", "darkColors", "text", "metrics", "font")
    for (k in root.keys) if (k !in known) warnings += "\"$k\" is not something a skin can set"

    return SkinSpec(
        displayName = str("name")?.take(40)?.takeIf { it.isNotBlank() },
        base = base,
        style = style,
        colors = colors("colors"),
        darkColors = colors("darkColors"),
        text = numbers("text", TEXT_KEYS.associateWith { TEXT_RANGE }),
        metrics = numbers("metrics", METRIC_RANGES),
        fontFile = font,
        warnings = warnings,
    )
}

/** [base] with the named colours replaced. */
fun SkinColors.with(m: Map<String, Color>): SkinColors = if (m.isEmpty()) this else copy(
    background = m["background"] ?: background, sidebar = m["sidebar"] ?: sidebar, selected = m["selected"] ?: selected,
    text = m["text"] ?: text, secondary = m["secondary"] ?: secondary, faint = m["faint"] ?: faint,
    divider = m["divider"] ?: divider, scrim = m["scrim"] ?: scrim, link = m["link"] ?: link, canvas = m["canvas"] ?: canvas,
    accent = m["accent"] ?: accent, onAccent = m["onAccent"] ?: onAccent, accentSoft = m["accentSoft"] ?: accentSoft,
    header = m["header"] ?: header, rail = m["rail"] ?: rail, railText = m["railText"] ?: railText,
    railSelected = m["railSelected"] ?: railSelected, event = m["event"] ?: event, eventLine = m["eventLine"] ?: eventLine,
    today = m["today"] ?: today, badge = m["badge"] ?: badge,
)

fun SkinType.with(m: Map<String, Float>): SkinType = if (m.isEmpty()) this else copy(
    caption = m["caption"] ?: caption, small = m["small"] ?: small, detail = m["detail"] ?: detail, body = m["body"] ?: body,
    heading = m["heading"] ?: heading, title = m["title"] ?: title, editorTitle = m["editorTitle"] ?: editorTitle,
    editor = m["editor"] ?: editor, display = m["display"] ?: display,
)

fun SkinMetrics.with(m: Map<String, Float>): SkinMetrics = if (m.isEmpty()) this else copy(
    xs = m["xs"] ?: xs, s = m["s"] ?: s, m = m["m"] ?: this.m, l = m["l"] ?: l, xl = m["xl"] ?: xl,
    cornerSmall = m["cornerSmall"] ?: cornerSmall, cornerLarge = m["cornerLarge"] ?: cornerLarge,
    rowHeight = m["rowHeight"] ?: rowHeight, iconSize = m["iconSize"] ?: iconSize, railWidth = m["railWidth"] ?: railWidth,
)

/**
 * The skin [spec] describes when the system is [systemDark]: its base, then
 * `colors`, then `darkColors` if the result is dark, then text and metrics.
 */
fun resolveSkin(name: String, spec: SkinSpec, systemDark: Boolean, font: FontFamily?, icons: SkinIcons, look: SystemLook = SystemLook.None): Skin {
    val dark = when (spec.base) {
        SkinBase.Light -> false
        SkinBase.Dark -> true
        SkinBase.System, SkinBase.Native -> systemDark
    }
    val base = when {
        spec.base == SkinBase.Native -> nativeSkin(dark, look)
        dark -> DarkSkin
        else -> LightSkin
    }
    var colors = base.colors.with(spec.colors)
    if (dark) colors = colors.with(spec.darkColors)
    return base.copy(
        name = name, dark = dark, colors = colors, type = base.type.with(spec.text), metrics = base.metrics.with(spec.metrics),
        font = font ?: base.font, icons = icons, style = spec.style ?: base.style,
    )
}
