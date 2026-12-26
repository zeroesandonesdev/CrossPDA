package org.crosspda.hub.desktop.ui.components

// The device's Markdown subset, for the Notes View (design D9): a port of
// lib/PimUi/src/PimMarkdown.cpp, so the desktop renders a body as the device
// does. Both are checked against test/pim_fixtures/markdown/cases.json. One
// block per line; each text run is an exact range of the source with the
// markers outside it. A marker is formatting only if it is closed on the same
// line, otherwise it is text. Ranges count UTF-16 units, not bytes: a
// character at or above U+0080 counts as a word character as the device's
// UTF-8 bytes do, so the result is the same.

const val STYLE_BOLD = 1
const val STYLE_ITALIC = 2
const val STYLE_UNDERLINE = 4

enum class RunKind { Text, Image, Attachment }

/** [start], [end]: the text, or the whole link. [nameStart], [nameEnd]: a link's name (its target if the name is empty). */
data class MdRun(val start: Int, val end: Int, val kind: RunKind = RunKind.Text, val style: Int = 0, val nameStart: Int = 0, val nameEnd: Int = 0)

enum class BlockKind { Paragraph, Heading, Bullet, Numbered, Checkbox, Code }

data class MdBlock(
    val kind: BlockKind,
    /** Heading 1-6; a list's indent in 2-space steps (a tab is 4 spaces). */
    val level: Int,
    val checked: Boolean,
    val number: Long,
    val lineStart: Int,
    val lineEnd: Int,
    val contentStart: Int,
    /** Checkbox: the ' ' or 'x' between the brackets. */
    val checkOffset: Int,
    val runs: List<MdRun>,
)

private fun isSpace(c: Char) = c == ' ' || c == '\t'

private fun isWordChar(c: Char) = c in 'a'..'z' || c in 'A'..'Z' || c in '0'..'9' || c.code >= 0x80

fun isMarkdownEscapable(c: Char) = c in "\\*_[]()<>#!`-+.~"

/** Nesting beyond this is text (as the device). */
private const val MAX_INLINE_DEPTH = 8

private class Line(val t: String) {
    fun startsWith(at: Int, end: Int, prefix: String): Boolean = at + prefix.length <= end && t.startsWith(prefix, at)

    fun find(from: Int, end: Int, needle: String): Int {
        var i = from
        while (i < end) {
            if (startsWith(i, end, needle)) return i
            i++
        }
        return end
    }

    fun runLength(at: Int, end: Int): Int {
        var i = at
        while (i < end && t[i] == t[at]) i++
        return i - at
    }

    fun escaped(lineStart: Int, at: Int): Boolean {
        var n = 0
        while (at - n > lineStart && t[at - n - 1] == '\\') n++
        return n and 1 != 0
    }

    fun findCloser(lineStart: Int, from0: Int, end: Int, marker: Char, count: Int): Int {
        var from = from0
        while (from < end) {
            if (t[from] != marker || escaped(lineStart, from)) {
                from++
                continue
            }
            val length = runLength(from, end)
            val flanked = !isSpace(t[from - 1]) && (marker != '_' || from + length >= end || !isWordChar(t[from + length]))
            if (length == count && flanked) return from
            from += length
        }
        return end
    }

    /** A link "[name](target)" from the '[' at [open]: (nameEnd, targetStart, close) or null. */
    fun link(open: Int, end: Int): Triple<Int, Int, Int>? {
        var nameEnd = open + 1
        while (nameEnd < end && t[nameEnd] != ']') {
            if (t[nameEnd] == '[') return null
            nameEnd++
        }
        if (nameEnd + 1 >= end || t[nameEnd + 1] != '(') return null
        val targetStart = nameEnd + 2
        var close = targetStart
        while (close < end && t[close] != ')') {
            if (isSpace(t[close]) || t[close] == '(' || t[close] == '[') return null
            close++
        }
        return if (close < end && close > targetStart) Triple(nameEnd, targetStart, close) else null
    }

    fun inline(start: Int, end: Int, style: Int, depth: Int, runs: MutableList<MdRun>) {
        fun text(a: Int, b: Int, s: Int = style) {
            if (a < b) runs += MdRun(a, b, style = s)
        }
        if (depth >= MAX_INLINE_DEPTH) {
            text(start, end)
            return
        }
        // Where a closer search already failed: later ones can only fail too (linear time per line).
        val noCloserFrom = Array(2) { IntArray(4) { end } }
        var noUnderlineCloseFrom = end
        var textStart = start
        var i = start
        while (i < end) {
            val c = t[i]
            if (c == '\\' && i + 1 < end && isMarkdownEscapable(t[i + 1])) {
                text(textStart, i)
                textStart = i + 1
                i += 2
                continue
            }
            if (c == '[' || (c == '!' && i + 1 < end && t[i + 1] == '[')) {
                val image = c == '!'
                val open = if (image) i + 1 else i
                val l = link(open, end)
                if (l != null && (image || startsWith(l.second, l.third, ":/"))) {
                    val (nameEnd, targetStart, close) = l
                    text(textStart, i)
                    val named = nameEnd > open + 1
                    runs += MdRun(
                        i, close + 1, if (image) RunKind.Image else RunKind.Attachment, style,
                        if (named) open + 1 else targetStart, if (named) nameEnd else close,
                    )
                    i = close + 1
                    textStart = i
                    continue
                }
            }
            if (i + 3 < noUnderlineCloseFrom && startsWith(i, end, "<u>")) {
                var close = find(i + 3, end, "</u>")
                while (close < end && escaped(start, close)) close = find(close + 1, end, "</u>")
                if (close >= end) noUnderlineCloseFrom = i + 3
                if (close < end && close > i + 3) {
                    text(textStart, i)
                    inline(i + 3, close, style or STYLE_UNDERLINE, depth + 1, runs)
                    i = close + 4
                    textStart = i
                    continue
                }
            }
            if (c == '*' || c == '_') {
                val count = runLength(i, end)
                val opens = count <= 3 && i + count < end && !isSpace(t[i + count]) && (c != '_' || i == start || !isWordChar(t[i - 1]))
                var close = end
                if (opens) {
                    val failed = noCloserFrom[if (c == '_') 1 else 0]
                    val searchFrom = i + count + 1
                    if (searchFrom < failed[count]) {
                        close = findCloser(start, searchFrom, end, c, count)
                        if (close >= end) failed[count] = searchFrom
                    }
                }
                if (close < end) {
                    val added = when (count) {
                        1 -> STYLE_ITALIC
                        2 -> STYLE_BOLD
                        else -> STYLE_BOLD or STYLE_ITALIC
                    }
                    text(textStart, i)
                    inline(i + count, close, style or added, depth + 1, runs)
                    i = close + count
                    textStart = i
                    continue
                }
                i += count
                continue
            }
            i++
        }
        text(textStart, end)
    }

    fun skipSpaces(at0: Int, end: Int): Int {
        var at = at0
        while (at < end && isSpace(t[at])) at++
        return at
    }

    fun isFence(lineStart: Int, end: Int): Boolean {
        val at = skipSpaces(lineStart, end)
        return at - lineStart <= 3 && (startsWith(at, end, "```") || startsWith(at, end, "~~~"))
    }
}

/** Parses [text]: one block per line, blank lines included ("\r\n" ends a line as "\n" does). */
fun parseMarkdown(text: String): List<MdBlock> {
    val l = Line(text)
    val out = ArrayList<MdBlock>()
    var inFence = false
    var lineStart = 0
    while (true) {
        var lineBreak = lineStart
        while (lineBreak < text.length && text[lineBreak] != '\n') lineBreak++
        val end = if (lineBreak > lineStart && text[lineBreak - 1] == '\r') lineBreak - 1 else lineBreak
        val runs = ArrayList<MdRun>()
        val fence = l.isFence(lineStart, end)
        if (fence || inFence) {
            if (fence) inFence = !inFence
            if (lineStart < end) runs += MdRun(lineStart, end)
            out += MdBlock(BlockKind.Code, 0, false, 0, lineStart, end, lineStart, 0, runs)
        } else {
            out += parseLine(l, lineStart, end, runs)
        }
        if (lineBreak >= text.length) break
        lineStart = lineBreak + 1
    }
    return out
}

private fun parseLine(l: Line, lineStart: Int, end: Int, runs: MutableList<MdRun>): MdBlock {
    val t = l.t
    var kind = BlockKind.Paragraph
    var level = 0
    var checked = false
    var number = 0L
    var contentStart = lineStart
    var checkOffset = 0
    val hashes = if (lineStart < end && t[lineStart] == '#') l.runLength(lineStart, end) else 0
    var indent = 0
    var at = lineStart
    while (at < end && isSpace(t[at])) {
        indent += if (t[at] == '\t') 4 else 1
        at++
    }
    if (hashes in 1..6 && (lineStart + hashes == end || isSpace(t[lineStart + hashes]))) {
        kind = BlockKind.Heading
        level = hashes
        contentStart = l.skipSpaces(lineStart + hashes, end)
    } else if (at + 1 < end && (t[at] == '-' || t[at] == '*' || t[at] == '+') && t[at + 1] == ' ') {
        val box = at + 2
        val isBox = box + 2 < end && t[box] == '[' && (t[box + 1] == ' ' || t[box + 1] == 'x' || t[box + 1] == 'X') &&
            t[box + 2] == ']' && (box + 3 == end || t[box + 3] == ' ')
        level = minOf(indent / 2, 255)
        if (isBox) {
            kind = BlockKind.Checkbox
            checked = t[box + 1] != ' '
            checkOffset = box + 1
            contentStart = if (box + 3 < end) box + 4 else end
        } else {
            kind = BlockKind.Bullet
            contentStart = box
        }
    } else {
        var digits = at
        var n = 0L
        while (digits < end && digits - at < 9 && t[digits] in '0'..'9') {
            n = n * 10 + (t[digits] - '0')
            digits++
        }
        if (digits > at && digits + 1 < end && (t[digits] == '.' || t[digits] == ')') && t[digits + 1] == ' ') {
            kind = BlockKind.Numbered
            number = n
            level = minOf(indent / 2, 255)
            contentStart = digits + 2
        }
    }
    l.inline(contentStart, end, 0, 0, runs)
    return MdBlock(kind, level, checked, number, lineStart, end, contentStart, checkOffset, runs)
}

/** [body] with the checkbox whose mark is at [checkOffset] ticked or cleared; every other character kept. */
fun toggleCheckbox(body: String, checkOffset: Int): String {
    val c = body.getOrNull(checkOffset) ?: return body
    if (c != ' ' && c != 'x' && c != 'X') return body
    return body.substring(0, checkOffset) + (if (c == ' ') 'x' else ' ') + body.substring(checkOffset + 1)
}

// A URL may hold one level of balanced brackets ("…/Foo_(bar)").
private val WEB_LINK = Regex("\\[([^\\[\\]\\n]+)]\\(((?:https?://|mailto:)(?:[^\\s()]|\\([^\\s()]*\\))+)\\)")

/** A web link "[name](https://…)" in a body: the whole link, its name and where it goes. */
data class WebLink(val start: Int, val end: Int, val nameStart: Int, val nameEnd: Int, val target: String)

/**
 * The web links in [b]'s line, which the device shows as written; the
 * desktop shows their names. Found on the source, before the line is split
 * into runs, so a name with emphasis or a URL with "__" still counts. Not
 * in code, not after an escaping backslash, and not inside an image or
 * attachment link.
 */
fun webLinks(body: String, b: MdBlock): List<WebLink> {
    if (b.kind == BlockKind.Code) return emptyList()
    val line = body.substring(b.contentStart, b.lineEnd)
    return WEB_LINK.findAll(line).mapNotNull { m ->
        val start = b.contentStart + m.range.first
        val end = b.contentStart + m.range.last + 1
        var slashes = 0
        while (start - slashes - 1 >= b.contentStart && body[start - slashes - 1] == '\\') slashes++
        val inLink = b.runs.any { it.kind != RunKind.Text && it.start < end && start < it.end }
        if (slashes % 2 == 1 || inLink) null else WebLink(start, end, start + 1, start + 1 + m.groupValues[1].length, m.groupValues[2])
    }.toList()
}
