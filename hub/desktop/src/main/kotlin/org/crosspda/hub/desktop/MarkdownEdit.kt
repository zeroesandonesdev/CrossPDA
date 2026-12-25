package org.crosspda.hub.desktop

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextRange
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.OffsetMapping
import androidx.compose.ui.text.input.TransformedText
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.input.VisualTransformation

// Note bodies are Markdown, edited as plain text (owner, 2026-12-25: "Text +
// toolbar"). Styling only colours and weights ranges of the text and never
// changes a character, so attachment links and Markdown the app doesn't show
// are saved exactly as they were.

private val HEADING = Regex("^#{1,6} ")
private val CHECKBOX = Regex("^\\s*[-*+] \\[[ xX]\\] ")
private val BULLET = Regex("^\\s*([-*+]|\\d+[.)]) ")
private val LINK = Regex("!?\\[[^\\]\\n]*\\]\\([^)\\n]*\\)")
private val BOLD = Regex("(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)\\1")
private val ITALIC = Regex("(?<![*_])([*_])(?=[^\\s*_])(.+?)(?<=[^\\s*_])\\1(?![*_])")

/** The styled form of [text]: headings bold, links coloured, bold and italic runs, list markers dimmed. */
fun styleMarkdown(text: String, link: Color, marker: Color): AnnotatedString = AnnotatedString.Builder(text).apply {
    var start = 0
    var fenced = false
    for (line in text.split('\n')) {
        val end = start + line.length
        if (line.trimStart().startsWith("```")) {
            fenced = !fenced
            addStyle(SpanStyle(color = marker), start, end)
        } else if (fenced) {
            // Code: plain text.
        } else if (HEADING.containsMatchIn(line)) {
            addStyle(SpanStyle(fontWeight = FontWeight.Bold), start, end)
        } else {
            (CHECKBOX.find(line) ?: BULLET.find(line))?.let { addStyle(SpanStyle(color = marker), start + it.range.first, start + it.range.last + 1) }
            for (m in BOLD.findAll(line)) addStyle(SpanStyle(fontWeight = FontWeight.Bold), start + m.range.first, start + m.range.last + 1)
            for (m in ITALIC.findAll(line)) addStyle(SpanStyle(fontStyle = FontStyle.Italic), start + m.range.first, start + m.range.last + 1)
        }
        if (!fenced) for (m in LINK.findAll(line)) addStyle(SpanStyle(color = link), start + m.range.first, start + m.range.last + 1)
        start = end + 1
    }
}.toAnnotatedString()

/** A text field transformation that styles Markdown without moving any character. */
class MarkdownStyle(private val link: Color, private val marker: Color) : VisualTransformation {
    override fun filter(text: AnnotatedString) = TransformedText(styleMarkdown(text.text, link, marker), OffsetMapping.Identity)

    override fun equals(other: Any?) = other is MarkdownStyle && other.link == link && other.marker == marker
    override fun hashCode() = link.hashCode() * 31 + marker.hashCode()
}

/** Wraps the selection in `**`, or inserts `****` with the caret between them. */
fun toggleBold(v: TextFieldValue): TextFieldValue {
    val s = v.selection.min
    val e = v.selection.max
    val t = v.text
    if (s >= 2 && e + 2 <= t.length && t.substring(s - 2, s) == "**" && t.substring(e, e + 2) == "**") {
        return TextFieldValue(t.removeRange(e, e + 2).removeRange(s - 2, s), TextRange(s - 2, e - 2))
    }
    return TextFieldValue(t.substring(0, s) + "**" + t.substring(s, e) + "**" + t.substring(e), TextRange(s + 2, e + 2))
}

/**
 * The start of each line the selection touches. A selection that ends just
 * after a newline doesn't take in the line that follows it.
 */
private fun lineStarts(v: TextFieldValue): List<Int> {
    val t = v.text
    val first = t.lastIndexOf('\n', v.selection.min - 1) + 1
    val last = if (v.selection.max > v.selection.min && v.selection.max > first && t.getOrNull(v.selection.max - 1) == '\n') {
        v.selection.max - 1
    } else {
        v.selection.max
    }
    val out = mutableListOf(first)
    var i = t.indexOf('\n', first)
    while (i in 0 until last) {
        out += i + 1
        i = t.indexOf('\n', i + 1)
    }
    return out
}

private enum class LineKind { Heading, Checkbox, List }

// After any indent: "## ", "- [x] ", "* ", "1. " and so on.
private val LINE_MARKER = Regex("^(#{1,6} |[-*+] \\[[ xX]\\] |[-*+] |\\d+[.)] )")

private fun kindOf(marker: String): LineKind = when {
    marker.startsWith("#") -> LineKind.Heading
    marker.contains('[') -> LineKind.Checkbox
    else -> LineKind.List
}

/**
 * Makes each selected line a [marker] line ("- ", "- [ ] ", "# "), or plain
 * text again if every one already is one of that kind (any heading level,
 * a ticked or unticked checkbox, any bullet or number). A line of another
 * kind has its marker replaced, never stacked; indents are kept.
 */
fun toggleLinePrefix(v: TextFieldValue, marker: String): TextFieldValue {
    val want = kindOf(marker)
    val t = v.text
    val starts = lineStarts(v)
    // Each line's marker start (after the indent) and marker text.
    val found = starts.map { at ->
        var i = at
        while (i < t.length && (t[i] == ' ' || t[i] == '\t')) i++
        val end = t.indexOf('\n', i).let { if (it < 0) t.length else it }
        i to LINE_MARKER.find(t.substring(i, end))?.value
    }
    val remove = found.all { (_, m) -> m != null && kindOf(m) == want }
    val sb = StringBuilder(t)
    var shiftFirst = 0
    var shiftTotal = 0
    for ((index, pair) in found.withIndex().reversed()) {
        val (at, old) = pair
        val cut = old?.length ?: 0
        val add = if (remove) "" else marker
        sb.replace(at, at + cut, add)
        val delta = add.length - cut
        shiftTotal += delta
        if (index == 0) shiftFirst = delta
    }
    val newStart = (v.selection.min + shiftFirst).coerceAtLeast(starts.first())
    val newEnd = (v.selection.max + shiftTotal).coerceAtLeast(newStart)
    return TextFieldValue(sb.toString(), TextRange(newStart, newEnd))
}
