package org.crosspda.hub.desktop

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.LinkAnnotation
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextDecoration
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import org.crosspda.hub.desktop.ui.components.BlockKind
import org.crosspda.hub.desktop.ui.components.MdBlock
import org.crosspda.hub.desktop.ui.components.RunKind
import org.crosspda.hub.desktop.ui.components.STYLE_BOLD
import org.crosspda.hub.desktop.ui.components.STYLE_ITALIC
import org.crosspda.hub.desktop.ui.components.STYLE_UNDERLINE
import org.crosspda.hub.desktop.ui.components.inlineText
import org.crosspda.hub.desktop.ui.components.parseMarkdown
import org.crosspda.hub.desktop.ui.components.webLinks
import org.crosspda.hub.desktop.ui.components.toggleCheckbox
import java.io.File
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

private val MD_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

/** Runs as test/pim_ui/PimMarkdownTest.cpp describes them: "style:text" joined by "|"; img:name, file:name. */
private fun describe(text: String, b: MdBlock): String = b.runs.joinToString("|") { run ->
    when (run.kind) {
        RunKind.Image -> "img:" + text.substring(run.nameStart, run.nameEnd)
        RunKind.Attachment -> "file:" + text.substring(run.nameStart, run.nameEnd)
        RunKind.Text -> buildString {
            if (run.style and STYLE_BOLD != 0) append("B")
            if (run.style and STYLE_ITALIC != 0) append("I")
            if (run.style and STYLE_UNDERLINE != 0) append("U")
            append(":").append(text, run.start, run.end)
        }
    }
}

/** The Notes View's renderer (design D9), against the device parser's shared cases. */
class NoteMarkdownTest {
    @Test
    fun theSharedCasesParseAsOnTheDevice() {
        val doc = Json.parseToJsonElement(File(MD_FIXTURES, "markdown/cases.json").readText()).jsonObject
        val cases = doc["cases"]!!.jsonArray
        assertTrue(cases.size > 40)
        for (c in cases) {
            val text = c.jsonObject["text"]!!.jsonPrimitive.content
            val want = c.jsonObject["blocks"]!!.jsonArray.map { it.jsonObject }
            val got = parseMarkdown(text)
            assertEquals(want.size, got.size, text)
            for ((i, w: JsonObject) in want.withIndex()) {
                val b = got[i]
                val where = "$text, line $i"
                assertEquals(w["kind"]!!.jsonPrimitive.content, b.kind.name, where)
                assertEquals(w["runs"]!!.jsonPrimitive.content, describe(text, b), where)
                w["level"]?.let { assertEquals(it.jsonPrimitive.int, b.level, where) }
                w["checked"]?.let { assertEquals(it.jsonPrimitive.boolean, b.checked, where) }
                w["number"]?.let { assertEquals(it.jsonPrimitive.long, b.number, where) }
                // The fixture counts UTF-8 bytes, as the device does; this parser counts UTF-16 units.
                w["checkOffset"]?.let { assertEquals(it.jsonPrimitive.int, text.substring(0, b.checkOffset).encodeToByteArray().size, where) }
            }
        }
    }

    @Test
    fun aCheckboxMarkIsItsOnlyCharacterThatChanges() {
        val body = "- [ ] Buy posts\n  * [X] Nested\n**x**"
        val blocks = parseMarkdown(body)
        assertEquals(' ', body[blocks[0].checkOffset])
        val ticked = toggleCheckbox(body, blocks[0].checkOffset)
        assertEquals("- [x] Buy posts\n  * [X] Nested\n**x**", ticked)
        assertEquals("- [x] Buy posts\n  * [ ] Nested\n**x**", toggleCheckbox(ticked, parseMarkdown(ticked)[1].checkOffset))
        // Not a mark (the body changed underneath): nothing happens.
        assertEquals(body, toggleCheckbox(body, 0))
        assertEquals(body, toggleCheckbox(body, 999))
    }

    @Test
    fun crlfBodiesKeepTheirOffsets() {
        val body = "- [ ] a\r\n- [ ] b"
        val blocks = parseMarkdown(body)
        assertEquals(BlockKind.Checkbox, blocks[1].kind)
        assertEquals("- [ ] a\r\n- [x] b", toggleCheckbox(body, blocks[1].checkOffset))
    }

    /** The rendered line and its link targets, as the View draws [line]. */
    private fun rendered(line: String): Pair<String, List<String>> {
        val t = inlineText(line, parseMarkdown(line).single(), Color.Blue, Color.Gray, done = false)
        return t.text to t.getLinkAnnotations(0, t.length).map { (it.item as LinkAnnotation.Url).url }.distinct()
    }

    @Test
    fun webLinksShowTheirNames() {
        assertEquals("See the site and [x](ftp://no)." to listOf("https://example.com/a"), rendered("See [the site](https://example.com/a) and [x](ftp://no)."))
        // Found on the source: emphasis in the name, "__" or brackets in the URL.
        val (bold, boldLinks) = rendered("[**big** deal](https://x.org)")
        assertEquals("big deal" to listOf("https://x.org"), bold to boldLinks)
        val styled = inlineText("[**big** deal](https://x.org)", parseMarkdown("[**big** deal](https://x.org)").single(), Color.Blue, Color.Gray, false)
        assertTrue(styled.spanStyles.any { it.item.fontWeight == FontWeight.Bold && it.start == 0 && it.end == 3 })
        assertEquals("doc" to listOf("https://e.com/a__b__c"), rendered("[doc](https://e.com/a__b__c)"))
        assertEquals("Foo" to listOf("https://en.wikipedia.org/wiki/Foo_(bar)"), rendered("[Foo](https://en.wikipedia.org/wiki/Foo_(bar))"))
        assertEquals("mail me" to listOf("mailto:a@b.org"), rendered("[mail me](mailto:a@b.org)"))
        // Escaped, it is text; in code it is text; an attachment stays an attachment.
        assertEquals("[a](https://x)" to emptyList<String>(), rendered("\\[a](https://x)"))
        val code = "```\n[a](https://x)\n```"
        assertTrue(parseMarkdown(code).flatMap { webLinks(code, it) }.isEmpty())
        assertEquals("\uD83D\uDCCE plan.pdf" to emptyList<String>(), rendered("[plan.pdf](:/abc)"))
    }

    @Test
    fun theRenderedTextHidesMarkersAndStylesRuns() {
        val body = "Ring about the **boiler** [manual](https://example.com) ![p](:/1) [plan.pdf](:/2)"
        val b = parseMarkdown(body).single()
        val t = inlineText(body, b, Color.Blue, Color.Gray, done = false)
        assertEquals("Ring about the boiler manual \uD83D\uDDBC p \uD83D\uDCCE plan.pdf", t.text)
        val at = t.text.indexOf("boiler")
        assertTrue(t.spanStyles.any { it.item.fontWeight == FontWeight.Bold && it.start == at && it.end == at + 6 })
        assertTrue(t.getLinkAnnotations(0, t.length).any { (it.item as? LinkAnnotation.Url)?.url == "https://example.com" })
        // A ticked item is struck through.
        val done = parseMarkdown("- [x] Fix the hinge").single()
        val dt = inlineText("- [x] Fix the hinge", done, Color.Blue, Color.Gray, done = true)
        assertEquals("Fix the hinge", dt.text)
        assertTrue(dt.spanStyles.any { it.item.textDecoration == TextDecoration.LineThrough })
    }
}
