package org.crosspda.hub.desktop

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.v2.runComposeUiTest
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.TimelineRow
import org.crosspda.hub.desktop.ui.skin.COLOR_KEYS
import org.crosspda.hub.desktop.ui.skin.DarkColors
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.DefaultType
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LoadedSkin
import org.crosspda.hub.desktop.ui.skin.urlsAreLocal
import org.crosspda.hub.desktop.ui.skin.LightColors
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SKIN_ICON_LIMIT
import org.crosspda.hub.desktop.ui.skin.SKIN_START_MARKER
import org.crosspda.hub.desktop.ui.skin.SVG_USE_LIMIT
import org.crosspda.hub.desktop.ui.skin.svgProblem
import org.crosspda.hub.desktop.ui.skin.drawSvgIcon
import org.crosspda.hub.desktop.ui.skin.SKIN_JSON_LIMIT
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.SkinBase
import org.crosspda.hub.desktop.ui.skin.SkinChoice
import org.crosspda.hub.desktop.ui.skin.SkinController
import org.crosspda.hub.desktop.ui.skin.SkinStyle
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightColors
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.onWindows
import org.crosspda.hub.desktop.ui.skin.micaVariant
import org.crosspda.hub.desktop.ui.skin.windows.SystemLook
import org.crosspda.hub.desktop.ui.skin.NativeType
import org.crosspda.hub.desktop.OPTIONS_LIMIT
import org.crosspda.hub.desktop.Options
import org.crosspda.hub.desktop.OptionsFile
import org.crosspda.hub.desktop.ui.skin.SkinFileException
import org.crosspda.hub.desktop.ui.skin.SkinIcons
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.desktop.ui.skin.builtInSkin
import org.crosspda.hub.desktop.ui.skin.isSkinFolderName
import org.crosspda.hub.desktop.ui.skin.listSkinFolders
import org.crosspda.hub.desktop.ui.skin.loadSkinFolder
import org.crosspda.hub.desktop.ui.skin.parseColor
import org.crosspda.hub.desktop.ui.skin.parseSkinJson
import org.crosspda.hub.desktop.ui.skin.resolveSkin
import org.crosspda.hub.desktop.ui.skin.skinsFolder
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonPrimitive
import java.io.File
import java.nio.file.Files
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

// Skins (hub-desktop-redesign 1.1-1.3, design D4, D5).

private const val SVG = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><circle cx="12" cy="12" r="8" fill="#ff0000"/></svg>"""

@OptIn(ExperimentalTestApi::class)
class SkinTest {
    private val folders = ArrayList<File>()
    private val controllers = ArrayList<SkinController>()
    private val optionOwners = ArrayList<Options>()

    @AfterTest
    fun cleanUp() {
        controllers.forEach { it.awaitIdle(); it.close() }
        optionOwners.forEach { it.close() }
        folders.forEach { it.deleteRecursively() }
    }

    private fun controller(store: File, windows: Boolean = false, load: (File, String) -> LoadedSkin = ::loadSkinFolder) =
        SkinController(store, Options(store).also { optionOwners += it }, load, readLook = { SystemLook.None }, windows = windows)
            .also { controllers += it }

    private fun saveSkin(store: File, key: String) = OptionsFile(File(store, "options.json")).write("skin", JsonPrimitive(key))

    private fun store(): File = Files.createTempDirectory("hub-skin").toFile().also { folders += it }

    private fun skinFolder(store: File, name: String, json: String): File =
        File(skinsFolder(store), name).apply { mkdirs(); File(this, "skin.json").writeText(json) }

    @Test
    fun colorsParse() {
        assertEquals(Color(0xFF3D7BE0), parseColor("#3D7BE0"))
        assertEquals(Color(0x803D7BE0), parseColor("#803d7be0"))
        assertNull(parseColor("3D7BE0"))
        assertNull(parseColor("#3D7BE"))
        assertNull(parseColor("#GG7BE0"))
    }

    @Test
    fun aPartialSkinOverridesOnlyWhatItNames() {
        val spec = parseSkinJson("""{"base":"light","colors":{"accent":"#112233"},"text":{"body":16}}""")
        assertEquals(emptyList(), spec.warnings)
        val skin = resolveSkin("Sea", spec, systemDark = true, font = null, icons = SkinIcons.BuiltIn)
        assertEquals(Color(0xFF112233), skin.colors.accent)
        assertEquals(16f, skin.type.body)
        // Everything else from the light base, whatever the system says.
        assertEquals(LightColors.copy(accent = Color(0xFF112233)), skin.colors)
        assertEquals(DefaultType.copy(body = 16f), skin.type)
        assertEquals(false, skin.dark)
    }

    @Test
    fun badValuesAreSkippedWithAWarning() {
        val spec = parseSkinJson(
            """{"base":"blue","colors":{"accent":"red","rail":"#102030","glow":"#FFFFFF"},"text":{"body":200,"title":"big"},
               "metrics":{"rowHeight":5,"iconSize":20,"layout":3},"font":"../x.ttf","panels":["a"]}""",
        )
        assertEquals(SkinBase.Light, spec.base)
        assertEquals(mapOf("rail" to Color(0xFF102030)), spec.colors)
        assertEquals(emptyMap(), spec.text)
        assertEquals(mapOf("iconSize" to 20f), spec.metrics)
        assertNull(spec.fontFile)
        val w = spec.warnings.joinToString("\n")
        for (bit in listOf("base", "colors.accent", "colors.glow", "text.body", "text.title", "metrics.rowHeight", "metrics.layout", "font", "panels")) {
            assertTrue(bit in w, "no warning about $bit in:\n$w")
        }
    }

    @Test
    fun brokenJsonIsRefused() {
        assertFailsWith<SkinFileException> { parseSkinJson("""{"base":"light",""") }
        assertFailsWith<SkinFileException> { parseSkinJson("""["light"]""") }
    }

    @Test
    fun aSystemBaseFollowsTheSystemAndTakesDarkColors() {
        val spec = parseSkinJson("""{"base":"system","colors":{"accent":"#111111"},"darkColors":{"accent":"#EEEEEE","rail":"#000000"}}""")
        val light = resolveSkin("S", spec, systemDark = false, font = null, icons = SkinIcons.BuiltIn)
        val dark = resolveSkin("S", spec, systemDark = true, font = null, icons = SkinIcons.BuiltIn)
        assertEquals(Color(0xFF111111), light.colors.accent)
        assertEquals(LightColors.rail, light.colors.rail)
        assertEquals(Color(0xFFEEEEEE), dark.colors.accent)
        assertEquals(Color(0xFF000000), dark.colors.rail)
        assertEquals(DarkColors.background, dark.colors.background)
        assertTrue(dark.dark)
    }

    @Test
    fun everyColourRoleCanBeSet() {
        val json = COLOR_KEYS.joinToString(",", "{\"colors\":{", "}}") { "\"$it\":\"#010203\"" }
        val skin = resolveSkin("All", parseSkinJson(json), false, null, SkinIcons.BuiltIn)
        val c = skin.colors
        val all = listOf(
            c.background, c.sidebar, c.selected, c.text, c.secondary, c.faint, c.divider, c.scrim, c.link, c.canvas, c.accent,
            c.onAccent, c.accentSoft, c.header, c.rail, c.railText, c.railSelected, c.event, c.eventLine, c.today, c.badge,
        )
        assertEquals(COLOR_KEYS.size, all.size)
        assertTrue(all.all { it == Color(0xFF010203) })
    }

    @Test
    fun builtInSkinsFollowTheChoice() {
        assertEquals(LightSkin, builtInSkin(SkinChoice.System, dark = false))
        assertEquals(DarkSkin, builtInSkin(SkinChoice.System, dark = true))
        assertEquals(LightSkin, builtInSkin(SkinChoice.Light, dark = true))
        assertEquals(DarkSkin, builtInSkin(SkinChoice.Dark, dark = false))
        for (c in listOf(SkinChoice.System, SkinChoice.Light, SkinChoice.Dark, SkinChoice.User("Sea"))) assertEquals(c, SkinChoice.parse(c.key))
        assertEquals(SkinChoice.System, SkinChoice.parse("user:../x"))
        assertEquals(SkinChoice.System, SkinChoice.parse("nonsense"))
    }

    @Test
    fun nativeIsABuiltInSkinFollowingTheSystem() {
        assertEquals(NativeLightSkin, builtInSkin(SkinChoice.Native, dark = false))
        assertEquals(NativeDarkSkin, builtInSkin(SkinChoice.Native, dark = true))
        assertEquals("native", SkinChoice.Native.key)
        assertEquals(SkinChoice.Native, SkinChoice.parse("native"))
        assertEquals(SkinStyle.Fluent, NativeLightSkin.style)
        assertEquals(SkinStyle.Fluent, NativeDarkSkin.style)
        assertTrue(NativeDarkSkin.dark)
        // The built-in Light and Dark keep today's drawing.
        for (s in listOf(LightSkin, DarkSkin)) assertEquals(SkinStyle.Classic, s.style)
    }

    @Test
    fun aNativeBaseTakesNativeValuesAndFollowsTheSystem() {
        val spec = parseSkinJson("""{"base":"native","colors":{"accent":"#112233"}}""")
        assertEquals(emptyList(), spec.warnings)
        assertEquals(SkinBase.Native, spec.base)
        val light = resolveSkin("N", spec, systemDark = false, font = null, icons = SkinIcons.BuiltIn)
        val dark = resolveSkin("N", spec, systemDark = true, font = null, icons = SkinIcons.BuiltIn)
        assertEquals(NativeLightColors.copy(accent = Color(0xFF112233)), light.colors)
        assertEquals(NativeType, light.type)
        assertEquals(SkinStyle.Fluent, light.style)
        assertEquals(false, light.dark)
        assertTrue(dark.dark)
        assertEquals(NativeDarkSkin.colors.background, dark.colors.background)
        assertEquals(SkinStyle.Fluent, dark.style)
    }

    @Test
    fun aSkinFileCanChooseTheStyle() {
        val fluentLight = parseSkinJson("""{"base":"light","style":"fluent"}""")
        assertEquals(emptyList(), fluentLight.warnings)
        assertEquals(SkinStyle.Fluent, resolveSkin("F", fluentLight, false, null, SkinIcons.BuiltIn).style)
        val classicNative = parseSkinJson("""{"base":"native","style":"classic"}""")
        assertEquals(SkinStyle.Classic, resolveSkin("C", classicNative, false, null, SkinIcons.BuiltIn).style)
        // No style: the base's.
        assertEquals(SkinStyle.Classic, resolveSkin("L", parseSkinJson("""{"base":"dark"}"""), false, null, SkinIcons.BuiltIn).style)
    }

    @Test
    fun anUnknownStyleFallsBackToTheBases() {
        for (bad in listOf("\"round\"", "3", "{}", "\"Fluent\"")) {
            val spec = parseSkinJson("""{"base":"native","style":$bad}""")
            assertNull(spec.style, "style $bad")
            assertTrue(spec.warnings.any { "style" in it }, "no style warning for $bad: ${spec.warnings}")
            assertEquals(SkinStyle.Fluent, resolveSkin("N", spec, false, null, SkinIcons.BuiltIn).style)
        }
        val light = parseSkinJson("""{"base":"light","style":"round"}""")
        assertEquals(SkinStyle.Classic, resolveSkin("L", light, false, null, SkinIcons.BuiltIn).style)
    }

    @Test
    fun aNativeChoiceIsSavedAndUsed() {
        val s = store()
        val skins = controller(s)
        skins.select(SkinChoice.Native)
        skins.awaitIdle()
        assertEquals(SkinChoice.Native, skins.choice)
        assertNull(skins.loaded)
        assertEquals(NativeDarkSkin, skins.skin(systemDark = true))
        assertTrue("\"native\"" in File(s, "options.json").readText())
        val again = controller(s)
        again.start()
        again.awaitIdle()
        assertEquals(SkinChoice.Native, again.choice)
        assertEquals(NativeLightSkin, again.skin(systemDark = false))
    }

    @Test
    fun folderNamesAreChecked() {
        assertTrue(isSkinFolderName("Sea Blue_2"))
        for (bad in listOf("", ".hidden", "a/b", "a\\b", "..", "a..b", "x".repeat(41))) assertTrue(!isSkinFolderName(bad), bad)
    }

    @Test
    fun aSkinFolderLoadsWithIconsAndSkipsWhatItCantUse() {
        val s = store()
        val dir = skinFolder(s, "Sea", """{"name":"Sea","colors":{"accent":"#112233"},"font":"missing.ttf"}""")
        File(dir, "agenda.svg").writeText(SVG)
        File(dir, "notes.svg").writeBytes(ByteArray(SKIN_ICON_LIMIT + 1))
        val loaded = loadSkinFolder(skinsFolder(s), "Sea")
        // Drawn once on load: a red circle in the middle, clear in the corner.
        val agenda = assertNotNull(loaded.icons.drawn[IconId.Agenda]).toPixelMap()
        assertTrue(agenda[agenda.width / 2, agenda.height / 2].red > 0.9f)
        assertEquals(0f, agenda[0, 0].alpha)
        assertNull(loaded.icons.drawn[IconId.Notes])
        assertNull(loaded.fontBytes)
        val w = loaded.warnings.joinToString("\n")
        assertTrue("missing.ttf" in w && "notes.svg" in w, w)
        assertEquals("Sea", loaded.resolve(false).name)
        assertEquals(Color(0xFF112233), loaded.resolve(false).colors.accent)
    }

    @Test
    fun filesOutsideTheSkinFolderAreNotRead() {
        val s = store()
        val outside = File(s, "secret.svg").apply { writeText(SVG) }
        val dir = skinFolder(s, "Sneaky", "{}")
        Files.createSymbolicLink(File(dir, "agenda.svg").toPath(), outside.toPath())
        val loaded = loadSkinFolder(skinsFolder(s), "Sneaky")
        assertNull(loaded.icons.drawn[IconId.Agenda])
        assertFailsWith<SkinFileException> { loadSkinFolder(skinsFolder(s), "../Sneaky") }
        // A font linked to a file in the same store is refused too, and a linked skin.json.
        val font = File(s, "font.ttf").apply { writeBytes(ByteArray(10)) }
        val fontDir = skinFolder(s, "FontLink", """{"font":"f.ttf"}""")
        Files.createSymbolicLink(File(fontDir, "f.ttf").toPath(), font.toPath())
        assertTrue("not found" in loadSkinFolder(skinsFolder(s), "FontLink").warnings.joinToString())
        val jsonDir = File(skinsFolder(s), "JsonLink").apply { mkdirs() }
        Files.createSymbolicLink(File(jsonDir, "skin.json").toPath(), File(s, "outside.json").apply { writeText("{}") }.toPath())
        assertFailsWith<SkinFileException> { loadSkinFolder(skinsFolder(s), "JsonLink") }
        assertTrue("JsonLink" !in listSkinFolders(skinsFolder(s)))
        // A skin folder that is a link out of the skins folder is refused too.
        val elsewhere = File(s, "elsewhere").apply { mkdirs(); File(this, "skin.json").writeText("{}") }
        Files.createSymbolicLink(File(skinsFolder(s), "Linked").toPath(), elsewhere.toPath())
        assertFailsWith<SkinFileException> { loadSkinFolder(skinsFolder(s), "Linked") }
        assertTrue("Linked" !in listSkinFolders(skinsFolder(s)))
    }

    @Test
    fun aHostileSvgIsSkippedAndTheBuiltInIconKept() {
        // Each <use> layer draws the one below ten times: billions of shapes if drawn.
        val layers = (1..9).joinToString("") { n ->
            "<g id=\"l$n\">" + (1..10).joinToString("") { "<use href=\"#l${n - 1}\"/>" } + "</g>"
        }
        val bomb = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24"><defs><circle id="l0" r="1"/>$layers</defs><use href="#l9"/></svg>"""
        assertEquals("has more than $SVG_USE_LIMIT <use> elements", svgProblem(bomb.toByteArray()))
        val deep = "<svg xmlns=\"http://www.w3.org/2000/svg\">" + "<g>".repeat(100) + "</g>".repeat(100) + "</svg>"
        assertTrue("nested" in svgProblem(deep.toByteArray())!!)
        val entities = """<?xml version="1.0"?><!DOCTYPE svg [<!ENTITY a "aaaaaaaaaa">]><svg xmlns="http://www.w3.org/2000/svg">&a;</svg>"""
        assertTrue(svgProblem(entities.toByteArray()) != null)
        val huge = """<svg xmlns="http://www.w3.org/2000/svg" width="100000" height="100000"/>"""
        assertTrue("larger" in svgProblem(huge.toByteArray())!!)
        val external = """<svg xmlns="http://www.w3.org/2000/svg"><image href="file:///etc/passwd"/></svg>"""
        assertTrue(svgProblem(external.toByteArray()) != null)
        assertNull(svgProblem(SVG.toByteArray()))

        val s = store()
        val dir = skinFolder(s, "Hostile", "{}")
        File(dir, "agenda.svg").writeText(bomb)
        File(dir, "notes.svg").writeText(SVG)
        val loaded = loadSkinFolder(skinsFolder(s), "Hostile")
        assertNull(loaded.icons.drawn[IconId.Agenda])
        assertNotNull(loaded.icons.drawn[IconId.Notes])
        assertTrue("agenda.svg has more than" in loaded.warnings.joinToString(), loaded.warnings.toString())
    }

    /** The mark is written before the folder is read (fonts and SVGs are native code), and dropped if nothing loads. */
    @Test
    fun theStartMarkIsWrittenBeforeLoadingAndDroppedWhenNothingLoads() {
        val s = store()
        skinFolder(s, "Sea", "{}")
        val mark = File(s, SKIN_START_MARKER)
        var seenDuringLoad = false
        val failing = controller(s) { _, _ ->
            seenDuringLoad = mark.exists()
            throw SkinFileException("no")
        }
        failing.select(SkinChoice.User("Sea"))
        failing.awaitIdle()
        assertTrue(seenDuringLoad)
        assertTrue(!mark.exists())
        seenDuringLoad = false
        val working = controller(s) { dir, name -> seenDuringLoad = mark.exists(); loadSkinFolder(dir, name) }
        working.select(SkinChoice.User("Sea"))
        working.awaitIdle()
        assertTrue(seenDuringLoad)
        assertTrue(mark.exists()) // until a frame is drawn with it
    }

    /** Only a frame drawn with the user skin in use clears the mark, whatever order the work runs in. */
    @Test
    fun onlyAFrameWithTheLoadedSkinClearsTheMark() {
        val s = store()
        skinFolder(s, "Sea", "{}")
        val mark = File(s, SKIN_START_MARKER)
        val gate = java.util.concurrent.CountDownLatch(1)
        val slow = controller(s) { dir, name -> gate.await(); loadSkinFolder(dir, name) }
        slow.select(SkinChoice.User("Sea"))
        // A frame drawn with the built-in skin, queued behind the slow load.
        slow.frameDrawn(null)
        gate.countDown()
        slow.awaitIdle()
        assertTrue(mark.exists())
        val first = assertNotNull(slow.loaded)
        // A frame drawn before a reload, with the skin that was replaced.
        slow.select(SkinChoice.User("Sea"))
        slow.frameDrawn(first)
        slow.awaitIdle()
        assertTrue(slow.loaded !== first)
        assertTrue(mark.exists())
        slow.frameDrawn(slow.loaded)
        slow.awaitIdle()
        assertTrue(!mark.exists())
    }

    @Test
    fun svgStylesAndOutsideUrlsAreRefused() {
        val styled = """<svg xmlns="http://www.w3.org/2000/svg"><style>@import url(http://x/a.css);</style></svg>"""
        assertEquals("uses <style>", svgProblem(styled.toByteArray()))
        assertTrue(urlsAreLocal("url(#grad)"))
        assertTrue(urlsAreLocal("fill: URL( '#g' ) ; stroke:url(\"#h\")"))
        for (bad in listOf("URL(http://x)", "url ( file:///etc/passwd )", "url(#a) url(http://b)", "url(#a", "uRl('data:image/png;base64,xx')")) {
            assertTrue(!urlsAreLocal(bad), bad)
        }
        val outside = """<svg xmlns="http://www.w3.org/2000/svg"><rect style="fill: URL ( http://x/p )"/></svg>"""
        assertEquals("links to another file", svgProblem(outside.toByteArray()))
    }

    @Test
    fun aSlowIconIsGivenUp() {
        assertFailsWith<java.util.concurrent.TimeoutException> { drawSvgIcon(SVG.toByteArray(), timeoutMs = 0) }
    }

    /** A user skin whose start crashed before the first frame isn't loaded at the next start. */
    @Test
    fun aSkinThatNeverDrewIsSkippedNextStart() {
        val s = store()
        skinFolder(s, "Sea", "{}")
        val first = controller(s)
        first.select(SkinChoice.User("Sea"))
        first.awaitIdle()
        assertTrue(File(s, SKIN_START_MARKER).exists())
        // No frameDrawn(): the start crashed. The next start uses the built-in skin.
        val second = controller(s)
        second.start()
        second.awaitIdle()
        assertNull(second.loaded)
        assertTrue("stopped the last start" in second.notice!!, second.notice)
        assertTrue(!File(s, SKIN_START_MARKER).exists())
        // A start that draws clears the mark, so the one after loads the skin.
        val third = controller(s)
        third.start()
        third.awaitIdle()
        assertNotNull(third.loaded)
        third.frameDrawn(third.loaded)
        third.awaitIdle()
        assertTrue(!File(s, SKIN_START_MARKER).exists())
        val fourth = controller(s)
        fourth.start()
        fourth.awaitIdle()
        assertNotNull(fourth.loaded)
    }

    @Test
    fun anOversizedSkinJsonIsRefused() {
        val s = store()
        skinFolder(s, "Big", "{\"name\":\"" + "x".repeat(SKIN_JSON_LIMIT) + "\"}")
        assertFailsWith<SkinFileException> { loadSkinFolder(skinsFolder(s), "Big") }
    }

    @Test
    fun skinFoldersAreListed() {
        val s = store()
        skinFolder(s, "beta", "{}")
        skinFolder(s, "Alpha", "{}")
        File(skinsFolder(s), "empty").mkdirs()
        File(skinsFolder(s), ".hidden").apply { mkdirs(); File(this, "skin.json").writeText("{}") }
        assertEquals(listOf("Alpha", "beta"), listSkinFolders(skinsFolder(s)))
        assertEquals(emptyList(), listSkinFolders(File(s, "none")))
    }

    @Test
    fun optionsKeepEveryOtherValueWhenTheSkinChanges() {
        val s = store()
        val f = File(s, "options.json")
        f.writeText("""{"startIn":"tasks","autoSync":true,"window":{"w":1100,"h":720},"recent":[1,2],"skin":"light"}""")
        val skins = controller(s)
        skins.select(SkinChoice.Dark)
        skins.awaitIdle()
        val back = Json.parseToJsonElement(f.readText())
        val want = Json.parseToJsonElement("""{"startIn":"tasks","autoSync":true,"window":{"w":1100,"h":720},"recent":[1,2],"skin":"dark"}""")
        assertEquals(want, back)
        assertTrue(!File(s, "options.json.part").exists())
        assertNull(skins.notice)
    }

    @Test
    fun aBrokenOptionsFileIsNotOverwritten() {
        val s = store()
        val f = File(s, "options.json")
        for (broken in listOf("{\"skin\":\"dark\", oops", "[1,2]", "{\"pad\":\"" + "x".repeat(OPTIONS_LIMIT) + "\"}")) {
            f.writeText(broken)
            val skins = controller(s)
            skins.start()
            skins.awaitIdle()
            assertTrue("options.json" in skins.notice!!, skins.notice)
            skins.select(SkinChoice.Dark)
            skins.awaitIdle()
            assertEquals(broken, f.readText())
            assertEquals(SkinChoice.Dark, skins.choice) // used for this session
            assertTrue("wasn't saved" in skins.notice!!, skins.notice)
        }
    }

    /** Scenario "User skin changes colours". */
    @Test
    fun userSkinChangesColours() = runComposeUiTest {
        val s = store()
        skinFolder(s, "Sea", """{"base":"light","colors":{"accent":"#123456"},"text":{"body":17}}""")
        val skins = controller(s)
        skins.start()
        skins.awaitIdle()
        skins.select(SkinChoice.User("Sea"))
        skins.awaitIdle()
        var seen: Skin? = null
        setContent { HubTheme(skin = skins.skin(false)) { seen = LocalSkin.current } }
        waitForIdle()
        assertEquals(Color(0xFF123456), seen!!.colors.accent)
        assertEquals(17f, seen!!.type.body)
        assertEquals(LightColors.copy(accent = Color(0xFF123456)), seen!!.colors)
        assertNull(skins.notice)
        assertEquals(listOf("Sea"), skins.available)
        // The choice is kept for the next start (once a frame was drawn with it).
        skins.frameDrawn(skins.loaded)
        skins.awaitIdle()
        val again = controller(s)
        again.start()
        again.awaitIdle()
        assertEquals(SkinChoice.User("Sea"), again.choice)
        assertNotNull(again.loaded)
    }

    /** Scenario "Broken skin file". */
    @Test
    fun brokenSkinFileFallsBackWithANotice() {
        val s = store()
        skinFolder(s, "Bad", """{"base":"dark","colors":""")
        saveSkin(s, "user:Bad")
        val skins = controller(s)
        skins.start()
        skins.awaitIdle()
        assertEquals(SkinChoice.User("Bad"), skins.choice)
        assertNull(skins.loaded)
        assertEquals(LightSkin, skins.skin(false))
        assertEquals(DarkSkin, skins.skin(true))
        val notice = assertNotNull(skins.notice)
        assertTrue("Bad" in notice && "can't be used" in notice, notice)
    }

    // 14.6: nothing saved gives Native on Windows and System elsewhere; a saved choice is kept.
    @Test
    fun nativeIsTheDefaultOnlyOnWindows() {
        assertEquals(SkinChoice.Native, SkinChoice.parse(null, windows = true))
        assertEquals(SkinChoice.System, SkinChoice.parse(null, windows = false))
        for (w in listOf(true, false)) {
            for (c in listOf(SkinChoice.System, SkinChoice.Light, SkinChoice.Dark, SkinChoice.Native, SkinChoice.User("Sea"))) {
                assertEquals(c, SkinChoice.parse(c.key, windows = w))
            }
            assertEquals(SkinChoice.System, SkinChoice.parse("nonsense", windows = w))
        }
        assertTrue(onWindows("Windows 11"))
        assertTrue(onWindows("Windows 10"))
        assertFalse(onWindows("Linux"))
        assertFalse(onWindows("Mac OS X"))
        assertFalse(onWindows(""))
    }

    @Test
    fun theControllerStartsInNativeOnWindowsUnlessAChoiceWasSaved() {
        val fresh = controller(store(), windows = true)
        assertEquals(SkinChoice.Native, fresh.choice)
        fresh.start()
        fresh.awaitIdle()
        assertEquals(SkinChoice.Native, fresh.choice)
        assertEquals(NativeLightSkin, fresh.skin(false))
        assertEquals(NativeDarkSkin, fresh.skin(true))

        val linux = controller(store(), windows = false)
        linux.start()
        linux.awaitIdle()
        assertEquals(SkinChoice.System, linux.choice)
        assertEquals(LightSkin, linux.skin(false))

        for (saved in listOf(SkinChoice.System, SkinChoice.Light, SkinChoice.Dark)) {
            val s = store()
            saveSkin(s, saved.key)
            val skins = controller(s, windows = true)
            skins.start()
            skins.awaitIdle()
            assertEquals(saved, skins.choice)
            assertNull(skins.notice)
        }
        // Native saved on Windows and the store copied to Linux: still Native.
        val copied = store()
        saveSkin(copied, "native")
        val onLinux = controller(copied, windows = false)
        onLinux.start()
        onLinux.awaitIdle()
        assertEquals(SkinChoice.Native, onLinux.choice)
    }

    @Test
    fun anUnreadableOptionsFileGivesThePlatformDefault() {
        val s = store()
        File(s, "options.json").writeText("{oops")
        val skins = controller(s, windows = true)
        skins.start()
        skins.awaitIdle()
        assertEquals(SkinChoice.Native, skins.choice)
        assertNotNull(skins.notice)
    }

    @Test
    fun aMissingSkinFolderFallsBackWithANotice() {
        val s = store()
        saveSkin(s, "user:Gone")
        val skins = controller(s)
        skins.start()
        skins.awaitIdle()
        assertEquals(LightSkin, skins.skin(false))
        assertTrue("Gone" in skins.notice!!)
    }

    @Test
    fun skippedValuesShowInTheNotice() {
        val s = store()
        skinFolder(s, "Typo", """{"colors":{"acent":"#123456"}}""")
        val skins = controller(s)
        skins.select(SkinChoice.User("Typo"))
        skins.awaitIdle()
        assertNotNull(skins.loaded)
        assertTrue("acent" in skins.notice!!, skins.notice)
    }

    @Composable
    private fun SampleScreen() {
        val c = LocalSkin.current.colors
        Column(Modifier.size(320.dp, 160.dp).background(c.background).testTag("sample")) {
            Box(Modifier.size(320.dp, 40.dp).background(c.rail))
            Label("Saturday 26 December", TextRole.Title)
            TimelineRow("09:00", "Walk with Sam", "Riverside", tag = "row", icon = IconId.Event)
            Box(Modifier.fillMaxSize())
        }
    }

    /** The sample screen draws with each built-in skin's colours (1.2; pixels, not a stored image, so fonts don't matter). */
    @Test
    fun sampleScreenDrawsInLightAndDark() = runComposeUiTest {
        var dark by mutableStateOf(false)
        setContent { HubTheme(dark = dark) { SampleScreen() } }
        for (skin in listOf(LightSkin, DarkSkin)) {
            dark = skin.dark
            waitForIdle()
            val px = onNodeWithTag("sample").captureToImage().toPixelMap()
            fun near(a: Color, b: Color) = kotlin.math.abs(a.red - b.red) < 0.02f && kotlin.math.abs(a.green - b.green) < 0.02f && kotlin.math.abs(a.blue - b.blue) < 0.02f
            assertTrue(near(px[5, 5], skin.colors.rail), "rail in ${skin.name}: ${px[5, 5]}")
            assertTrue(near(px[px.width - 3, px.height - 3], skin.colors.background), "background in ${skin.name}: ${px[px.width - 3, px.height - 3]}")
        }
    }

    @Composable
    private fun NativeSampleScreen() {
        val c = LocalSkin.current.colors
        Column(Modifier.size(320.dp, 160.dp).background(c.canvas).testTag("native-sample")) {
            Label("Saturday 26 December", TextRole.Title)
            TimelineRow("09:00", "Walk with Sam", "Riverside", tag = "native-row", icon = IconId.Event, selected = true)
            Box(Modifier.fillMaxSize())
        }
    }

    /** Task 14.2: the Native sample screen draws on the canvas colour, and a selected row has the accent bar at its start. */
    @Test
    fun nativeSampleScreenDrawsInLightAndDark() = runComposeUiTest {
        var dark by mutableStateOf(false)
        setContent { HubTheme(skin = if (dark) NativeDarkSkin else NativeLightSkin) { NativeSampleScreen() } }
        fun near(a: Color, b: Color) = kotlin.math.abs(a.red - b.red) < 0.02f && kotlin.math.abs(a.green - b.green) < 0.02f && kotlin.math.abs(a.blue - b.blue) < 0.02f
        for (skin in listOf(NativeLightSkin, NativeDarkSkin)) {
            dark = skin.dark
            waitForIdle()
            val px = onNodeWithTag("native-sample").captureToImage().toPixelMap()
            val corner = px[px.width - 3, px.height - 3]
            assertTrue(near(corner, skin.colors.canvas), "canvas in ${skin.name} dark=${skin.dark}: $corner")
            // Down the left edge: canvas, then the selected row with the short accent bar in its middle.
            val edge = (0 until px.height).map { px[1, it] }
            val bar = edge.indices.filter { near(edge[it], skin.colors.accent) }
            val fill = edge.indices.filter { near(edge[it], skin.colors.selected) }
            assertTrue(bar.isNotEmpty(), "accent bar in ${skin.name} dark=${skin.dark}")
            assertTrue(fill.isNotEmpty() && fill.first() < bar.first() && fill.last() > bar.last(), "the bar sits inside the selected row in ${skin.name} dark=${skin.dark}")
            assertTrue(near(px[px.width - 3, fill.first() + 1], skin.colors.selected), "the selection fills the row in ${skin.name} dark=${skin.dark}")
        }
    }

    /**
     * Task 14.8: the Mica variant leaves the canvas clear for the material and keeps a
     * selected row (text to read) opaque; side panes take the translucent layer fill.
     */
    @Test
    fun nativeSampleScreenInTheMicaVariant() = runComposeUiTest {
        var dark by mutableStateOf(false)
        setContent { HubTheme(skin = micaVariant(if (dark) NativeDarkSkin else NativeLightSkin)) { NativeSampleScreen() } }
        for (base in listOf(NativeLightSkin, NativeDarkSkin)) {
            dark = base.dark
            waitForIdle()
            val skin = micaVariant(base)
            val px = onNodeWithTag("native-sample").captureToImage().toPixelMap()
            val corner = px[px.width - 3, px.height - 3]
            assertTrue(corner.alpha < 0.02f, "clear canvas in dark=${base.dark}: $corner")
            val rowY = (0 until px.height).first { px[px.width - 3, it].alpha > 0.98f }
            val row = px[px.width - 3, rowY + 1]
            assertEquals(1f, row.alpha, "the selected row is opaque in dark=${base.dark}")
            assertEquals(base.colors.selected, skin.colors.selected)
            assertEquals(base.colors.background, skin.colors.background)
            assertEquals(base.colors.header, skin.colors.header)
            assertTrue(skin.colors.sidebar.alpha in 0.2f..0.6f, "translucent panes in dark=${base.dark}")
            assertEquals(SkinStyle.Fluent, skin.style)
        }
    }

    /** Task 14.2: the Native skin's text colours meet 4.5:1 on the surfaces they are drawn on, hover and press tints included. */
    @Test
    fun nativeTextHasEnoughContrast() {
        fun lin(v: Float) = if (v <= 0.04045f) v / 12.92 else Math.pow((v + 0.055) / 1.055, 2.4)
        fun lum(c: Color) = 0.2126 * lin(c.red) + 0.7152 * lin(c.green) + 0.0722 * lin(c.blue)
        fun over(top: Color, alpha: Float, under: Color) =
            Color(top.red * alpha + under.red * (1 - alpha), top.green * alpha + under.green * (1 - alpha), top.blue * alpha + under.blue * (1 - alpha))
        fun ratio(a: Color, b: Color): Double {
            val (hi, lo) = listOf(lum(a), lum(b)).sortedDescending()
            return (hi + 0.05) / (lo + 0.05)
        }
        val low = ArrayList<String>()
        for (skin in listOf(NativeLightSkin, NativeDarkSkin)) {
            val c = skin.colors
            val pairs = buildList {
                // Text on every surface; rows (on background and sidebar) also hovered, a 5% text tint.
                for (back in listOf("background" to c.background, "sidebar" to c.sidebar, "canvas" to c.canvas, "selected" to c.selected, "header" to c.header)) {
                    for (shade in listOf("" to back.second, "hovered " to over(c.text, 0.05f, back.second))) {
                        if (shade.first.isNotEmpty() && back.first !in listOf("background", "sidebar")) continue
                        add("text on ${shade.first}${back.first}" to (c.text to shade.second))
                        add("secondary on ${shade.first}${back.first}" to (c.secondary to shade.second))
                        add("faint on ${shade.first}${back.first}" to (c.faint to shade.second))
                    }
                }
                // Buttons on their surfaces, pressed: a 9% text tint.
                for (back in listOf("background" to c.background, "sidebar" to c.sidebar, "canvas" to c.canvas, "header" to c.header, "selected" to c.selected)) {
                    add("text on pressed ${back.first}" to (c.text to over(c.text, 0.09f, back.second)))
                }
                add("link on background" to (c.link to c.background))
                add("onAccent on accent" to (c.onAccent to c.accent))
                add("onAccent on pressed accent" to (c.onAccent to over(c.background, 0.09f, c.accent)))
                add("railText on rail" to (c.railText to c.rail))
                add("railText on selected rail" to (c.railText to over(c.railText, 0.09f, c.rail)))
                add("text on accentSoft" to (c.text to c.accentSoft))
                add("today on background" to (c.today to c.background))
                // 14.8, over Mica (its solid colour is about the canvas): the panes' translucent fill and the icon bar.
                val mica = micaVariant(skin).colors
                val pane = over(mica.sidebar.copy(alpha = 1f), mica.sidebar.alpha, c.canvas)
                for ((n, ink) in listOf("text" to c.text, "secondary" to c.secondary, "faint" to c.faint)) {
                    add("$n on Mica pane" to (ink to pane))
                    add("$n on hovered Mica pane" to (ink to over(c.text, 0.05f, pane)))
                }
                add("railText on Mica" to (mica.railText to c.canvas))
            }
            for ((name, pair) in pairs) {
                val r = ratio(pair.first, pair.second)
                if (r < 4.5) low += "${if (skin.dark) "dark" else "light"} $name: ${"%.2f".format(r)}"
            }
        }
        assertTrue(low.isEmpty(), low.joinToString("; "))
    }
}
