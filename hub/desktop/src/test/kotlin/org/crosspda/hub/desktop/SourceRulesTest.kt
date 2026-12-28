package org.crosspda.hub.desktop

import java.io.File
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

// Design D4: colours and text sizes live only in the skin (ui/skin) and the
// shared components (ui/components). Screens, panels and layouts take theirs
// from the skin, so a new look never means editing a screen. Panels and
// layouts also write no size as a number (16.13).

/** Patterns that mean a colour or a text size was written into the code. They match across line breaks. */
private val LITERALS = listOf(
    Regex("""\bColor\s*\(\s*0[xX]""") to "a colour literal (Color(0x...))",
    Regex("""\bColor\s*\(\s*(?!0[xX])[\d.]""") to "a colour literal (Color(r, g, b))",
    Regex("""\bColor\s*\(\s*(red|green|blue|alpha|color)\s*=""") to "a colour literal (Color(red = ...))",
    Regex("""\bColor\s*\.\s*(hsv|hsl)\s*\(""") to "a colour literal (Color.hsv/hsl)",
    Regex("""\bColor\s*\.\s*Companion\s*\.\s*(?!Transparent\b|Unspecified\b)\w""") to "a named colour (Color.Companion)",
    Regex(""""#[0-9A-Fa-f]{6}([0-9A-Fa-f]{2})?"""") to "a hex colour string",
    Regex("""\bColor\s*\.\s*(White|Black|Gray|LightGray|DarkGray|Red|Green|Blue|Yellow|Cyan|Magenta)\b""") to "a named colour",
    Regex("""\.\s*sp\b""") to "a text size (.sp)",
    Regex("""\.\s*em\b""") to "a text size (.em)",
    Regex("""\bTextUnit\s*\(""") to "a text size (TextUnit(...))",
    Regex("""\bfontSize\s*=""") to "a text size (fontSize =)",
)

/** A size written as a number (`8.dp`, `0.5.dp`, `12f.dp`), not a skin metric or a named constant. */
private val DP_LITERAL = Regex("""(?<![\w.])\d[\d_]*(\.\d+)?([eE][+-]?\d+)?[fF]?\s*\.\s*dp\b""")

/** Each `<number>.dp` in [text], as "line: what", in line order. Comments are skipped. */
fun dpViolations(text: String): List<String> {
    val code = withoutComments(text)
    return DP_LITERAL.findAll(code).map { m -> code.substring(0, m.range.first).count { it == '\n' } + 1 }
        .distinct().map { "$it: a size literal (<number>.dp)" }.toList()
}

/**
 * [text] with comments blanked out (line breaks kept, so offsets keep their
 * line). Strings stay, since a hex colour string is a literal too. Block
 * comments nest, and string templates (`"${...}"`) are code, as in Kotlin.
 */
fun withoutComments(text: String): String {
    val out = StringBuilder(text.length)
    var i = 0
    // Open strings (their delimiter) and, inside templates, code (null); the bottom is the file's code.
    val modes = ArrayList<String?>().apply { add(null) }
    val braces = ArrayList<Int>().apply { add(0) } // open braces per code level
    var depth = 0 // block comment nesting
    fun blank(n: Int) {
        for (k in 0 until n) out.append(if (text[i + k] == '\n') '\n' else ' ')
        i += n
    }
    fun keep(n: Int) {
        out.append(text, i, i + n)
        i += n
    }
    while (i < text.length) {
        val quote = modes.last()
        when {
            depth > 0 && text.startsWith("*/", i) -> { depth--; blank(2) }
            depth > 0 && text.startsWith("/*", i) -> { depth++; blank(2) }
            depth > 0 -> blank(1)
            quote == "\"\"\"" && text.startsWith("\"\"\"\"", i) -> keep(1) // a quote before the closing three
            quote != null && quote != "\"\"\"" && text[i] == '\\' && i + 1 < text.length -> keep(2)
            quote != null && quote != "'" && text.startsWith("\${", i) -> { keep(2); modes += null; braces += 0 }
            quote != null && text.startsWith(quote, i) -> { keep(quote.length); modes.removeAt(modes.lastIndex) }
            quote != null -> keep(1)
            text.startsWith("//", i) -> { while (i < text.length && text[i] != '\n') blank(1) }
            text.startsWith("/*", i) -> { depth = 1; blank(2) }
            text.startsWith("\"\"\"", i) -> { modes += "\"\"\""; keep(3) }
            text[i] == '"' || text[i] == '\'' -> { modes += text[i].toString(); keep(1) }
            text[i] == '{' -> { braces[braces.lastIndex]++; keep(1) }
            text[i] == '}' && braces.last() == 0 && modes.size > 1 -> { modes.removeAt(modes.lastIndex); braces.removeAt(braces.lastIndex); keep(1) }
            text[i] == '}' -> { if (braces.last() > 0) braces[braces.lastIndex]--; keep(1) }
            else -> keep(1)
        }
    }
    return out.toString()
}

/** Each literal in [text], as "line: what", in line order. Comments are skipped. */
fun literalViolations(text: String): List<String> {
    val code = withoutComments(text)
    return LITERALS.flatMap { (re, what) ->
        re.findAll(code).map { m -> code.substring(0, m.range.first).count { it == '\n' } + 1 to what }
    }.distinct().sortedBy { it.first }.map { (line, what) -> "$line: $what" }
}

class SourceRulesTest {
    private val sources = File("src/main/kotlin/org/crosspda/hub/desktop")
    private val allowed = listOf("ui/skin/", "ui/components/").map { File(sources, it).path + File.separator }

    @Test
    fun theCheckCatchesAPlantedLiteral() {
        val planted = """
            val p = LocalSkin.current.colors
            Box(Modifier.background(Color(0xFF123456)))
            Label("x", style = TextStyle(fontSize = 13.sp))
            // Color(0xFF000000) in a comment is fine
            val c = Color.White
            val h = "#A0B0C0"
        """.trimIndent()
        assertEquals(listOf("2: a colour literal (Color(0x...))", "3: a text size (.sp)", "3: a text size (fontSize =)", "5: a named colour", "6: a hex colour string"), literalViolations(planted))
        assertEquals(emptyList(), literalViolations("Box(Modifier.background(Color.Transparent).padding(8.dp))"))
    }

    @Test
    fun theCheckCatchesOtherSpellings() {
        val planted = """
            val a = Color(red = 0.2f, green = 0.3f, blue = 0.4f)
            val b = Color(0X80FFFFFF)
            val c = Color.Companion.White
            val d = Color.hsv(210f, 0.5f, 0.8f)
            val e = TextUnit(13f, TextUnitType.Sp)
            val f = 1.2.em
            val g = Color(
                0xFF102030,
            )
            val h = Color(alpha = 0.5f, red = 1f, green = 1f, blue = 1f)
            val i = Color.Companion.Transparent
        """.trimIndent()
        assertEquals(
            listOf(
                "1: a colour literal (Color(red = ...))", "2: a colour literal (Color(0x...))", "3: a named colour (Color.Companion)",
                "4: a colour literal (Color.hsv/hsl)", "5: a text size (TextUnit(...))", "6: a text size (.em)",
                "7: a colour literal (Color(0x...))", "10: a colour literal (Color(red = ...))",
            ),
            literalViolations(planted),
        )
    }

    @Test
    fun onlyRealCommentsAreSkipped() {
        val code = """
            val x = 2
                * Color(0xFF000000).alpha
            /* Color(0xFF000000)
             * still a comment: .sp
             /* nested */ Color.White
            */ val y = 3.sp
            val url = "http://example" ; val z = Color(0xFF000001)
            val q = "/* not a comment */" ; val w = 4.sp
            val t = "${'$'}{ if (a) "x" else "y" } // not a comment" ; val v = 5.sp
            val r = ${"\"\"\""}raw ${"\"\"\""}" ; val u = Color.White
            val s2 = "${'$'}{x}" // Color.Black
        """.trimIndent()
        assertEquals(listOf("2: a colour literal (Color(0x...))", "6: a text size (.sp)", "7: a colour literal (Color(0x...))", "8: a text size (.sp)", "9: a text size (.sp)", "10: a named colour"), literalViolations(code))
    }

    // Task 16.13: panels and layouts take sizes from the skin's metrics or a named constant.
    @Test
    fun theDpCheckCatchesAPlantedLiteral() {
        val planted = """
            Box(Modifier.padding(8.dp))
            Box(Modifier.border(0.5.dp, c.divider).width(12f.dp))
            Box(Modifier.width(GUTTER_WIDTH.dp).padding(skin.metrics.sDp)) // 4.dp in a comment is fine
            val w = 2 .dp
            val x = it.size.dp + s1.dp
        """.trimIndent()
        assertEquals(listOf("1: a size literal (<number>.dp)", "2: a size literal (<number>.dp)", "4: a size literal (<number>.dp)"), dpViolations(planted))
    }

    @Test
    fun noDpLiteralInPanelsOrLayouts() {
        assertTrue(sources.isDirectory, "run from hub/desktop: ${sources.absolutePath}")
        val found = listOf("ui/panels", "ui/layouts").flatMap { dir ->
            File(sources, dir).walkTopDown().filter { it.isFile && it.extension == "kt" }
                .flatMap { f -> dpViolations(f.readText()).map { "${f.relativeTo(sources)}:$it" } }.toList()
        }
        assertEquals(emptyList(), found, "Use a skin metric or a named constant instead:\n" + found.joinToString("\n"))
    }

    @Test
    fun noColourOrTextSizeOutsideTheSkinAndComponents() {
        assertTrue(sources.isDirectory, "run from hub/desktop: ${sources.absolutePath}")
        val found = sources.walkTopDown().filter { it.isFile && it.extension == "kt" }
            .filter { f -> allowed.none { f.path.startsWith(it) } }
            .flatMap { f -> literalViolations(f.readText()).map { "${f.relativeTo(sources)}:$it" } }
            .toList()
        assertEquals(emptyList(), found, "Take these from LocalSkin instead:\n" + found.joinToString("\n"))
    }
}
