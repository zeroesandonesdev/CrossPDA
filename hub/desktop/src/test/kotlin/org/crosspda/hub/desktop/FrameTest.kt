package org.crosspda.hub.desktop

import androidx.compose.ui.test.isFocused
import org.crosspda.hub.store.Item
import org.crosspda.hub.desktop.ui.components.DIALOG_WIDTH
import org.crosspda.hub.desktop.ui.components.SMALL_DIALOG_WIDTH
import androidx.compose.ui.test.isRoot
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.assertIsOff
import androidx.compose.runtime.key
import kotlinx.serialization.json.Json
import kotlinx.serialization.json.jsonObject
import org.crosspda.hub.desktop.ui.layouts.Panels
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.platform.ClipboardManager
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.assertIsSelected
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.test.getBoundsInRoot
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.assert
import org.crosspda.hub.desktop.ui.components.accentFillFor
import androidx.compose.ui.unit.dp
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.semantics.Role as UiRole
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import org.crosspda.hub.desktop.ui.components.CustomFrame
import org.crosspda.hub.desktop.ui.components.WindowControls
import androidx.compose.ui.test.click
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.requestFocus
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.test.withKeyDown
import androidx.compose.ui.text.AnnotatedString
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.crosspda.hub.desktop.ui.skin.HubTheme
import androidx.compose.runtime.setValue
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.platform.WindowInfo
import androidx.compose.ui.test.performMouseInput
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.NativeDarkSkin
import org.crosspda.hub.desktop.ui.skin.windows.SystemLook
import java.awt.Dimension
import org.crosspda.hub.desktop.ui.skin.SkinChoice
import org.crosspda.hub.desktop.ui.skin.SkinController
import org.crosspda.hub.desktop.ui.skin.skinsFolder
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.WallClock
import java.io.File
import java.nio.file.Files
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

// Tasks 2.1 and 2.2: the frame (icon bar, menus, toolbar, status bar), the
// Options window and the shortcuts, over the basic fixture.

private val F_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")
private val F_WINDOW = Size(1100f, 720f)

private object FrameClock : WallClock {
    override fun nowMs() = 1_798_804_800_000
}

@OptIn(ExperimentalTestApi::class)
class FrameTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private val closing = ArrayList<AutoCloseable>()
    private lateinit var store: PimStore
    private lateinit var folder: File
    private var copied: String? = null
    private val clipboard = object : ClipboardManager {
        override fun getText(): AnnotatedString? = copied?.let { AnnotatedString(it) }
        override fun setText(annotatedString: AnnotatedString) {
            copied = annotatedString.text
        }
    }

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        closing.forEach { it.close() }
        folders.forEach { it.deleteRecursively() }
    }

    private class FakeFiles : FileChooser {
        val asked = ArrayList<String>()
        override fun saveFile(defaultName: String): File? = null.also { asked += "save" }
        override fun openFile(): File? = null.also { asked += "open" }
    }

    private fun model(start: Section = Section.Notes): AppModel {
        folder = Files.createTempDirectory("hub-frame").toFile().also { folders += it }
        F_FIXTURES.resolve("logs/basic.log").copyTo(File(folder, "records-1.log"))
        store = PimStore(JvmFiles(), FrameClock, SecureRandomSource, folder.path)
        assertNotEquals(Log.OpenStatus.Failed, store.open().log.status)
        return AppModel(store, Any(), today = { 20270105 }, start = start).also { models += it }
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        repeat(2) {
            model.awaitIdle()
            waitForIdle()
        }
    }

    private fun ComposeUiTest.menu(model: AppModel, menu: String, entry: String) {
        onNodeWithTag("menu-$menu").performClick()
        waitForIdle()
        onNodeWithTag("menu-$menu-$entry").performClick()
        settle(model)
    }

    private fun ComposeUiTest.keys(model: AppModel, ctrl: Boolean = false, key: Key) {
        onRoot().performKeyInput { if (ctrl) withKeyDown(Key.CtrlLeft) { pressKey(key) } else pressKey(key) }
        settle(model)
    }

    private fun ComposeUiTest.open(model: AppModel, section: Section, title: String) {
        onNodeWithTag("section-${section.name}").performClick()
        settle(model)
        onNodeWithTag("row-$title").performClick()
        settle(model)
    }

    // Spec "Switching apps": a click or Ctrl+number shows the app; the status bar counts its items.
    @Test
    fun switchingApps() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        assertEquals(Section.Tasks, model.section)
        onNodeWithTag("status-position").assertTextEquals("3 tasks")
        onNodeWithTag("section-Notes").performClick()
        settle(model)
        onNodeWithTag("status-position").assertTextEquals("2 notes")
        keys(model, ctrl = true, key = Key.Four)
        assertEquals(Section.Tasks, model.section)
        onNodeWithTag("status-position").assertTextEquals("3 tasks")
        // Every bar entry has its number, in the bar's order.
        val numbers = listOf(Key.One, Key.Two, Key.Three, Key.Four, Key.Five, Key.Six, Key.Seven)
        for ((i, s) in Section.entries.withIndex()) {
            keys(model, ctrl = true, key = numbers[i])
            assertEquals(s, model.section)
        }
        // The selection's position.
        open(model, Section.Tasks, "Order gravel")
        onNodeWithTag("status-selection").assertTextEquals("Order gravel")
        onNodeWithTag("status-position").assertTextContains("of 3 tasks", substring = true)
    }

    // 16.6: pane widths in options.json "paneWidths". A width set in one run is used in the next; a hand-edited
    // too-large width is clamped to the pane's maximum; an unknown pane id is ignored and kept when others are saved.
    @Test
    fun paneWidthsAreSavedClampedAndKept() = runSkikoComposeUiTest(size = F_WINDOW) {
        val first = model(start = Section.Calendar)
        val options = Options(folder).also { closing += it }
        val file = File(folder, "options.json")
        var app by mutableStateOf(first to AppOptions(options, readSettings(options)).also { closing += it })
        setContent { HubTheme { key(app) { HubApp(app.first, options = app.second) {} } } }
        settle(first)
        fun width(id: String) = onNodeWithTag("divider-$id").fetchSemanticsNode().config[SemanticsProperties.ProgressBarRangeInfo].current
        fun saved() = readSettings(options).paneWidths
        fun waitSaved(want: (Map<String, Int>) -> Boolean) = waitUntil(timeoutMillis = 5_000) { want(saved()) }
        assertEquals(380f, width(Panels.CALENDAR_SIDE), 0.5f) // the default
        // The side panel is right of the calendar: Left widens it, 16 dp a press.
        onNodeWithTag("divider-${Panels.CALENDAR_SIDE}").requestFocus()
        onNodeWithTag("divider-${Panels.CALENDAR_SIDE}").performKeyInput { repeat(4) { pressKey(Key.DirectionLeft) } }
        settle(first)
        assertEquals(444f, width(Panels.CALENDAR_SIDE), 0.5f)
        waitSaved { it[Panels.CALENDAR_SIDE] == 444 }
        assertEquals(mapOf(Panels.CALENDAR_SIDE to 444), saved())

        // Hand-edited: the notebooks far too wide, and a pane this version doesn't know.
        val edited = Json.parseToJsonElement(file.readText()).jsonObject.toMutableMap()
        edited[OPTION_PANE_WIDTHS] = Json.parseToJsonElement("""{"calendar-side": 444, "notebooks": 5000, "mystery": 123}""")
        file.writeText(JsonObject(edited).toString())

        // The next run: the saved width is used, the too-large one clamped to 360, the unknown one ignored.
        val next = AppModel(store, Any(), today = { 20270105 }, start = Section.Calendar).also { models += it }
        app = next to AppOptions(options, readSettings(options)).also { closing += it }
        next.windowShown()
        settle(next)
        assertEquals(444f, width(Panels.CALENDAR_SIDE), 0.5f)
        next.show(Section.Notes)
        settle(next)
        assertEquals(360f, width(Panels.NOTEBOOKS), 0.5f)
        onNodeWithTag("divider-${Panels.NOTEBOOKS}").requestFocus()
        onNodeWithTag("divider-${Panels.NOTEBOOKS}").performKeyInput { pressKey(Key.MoveHome) }
        settle(next)
        assertEquals(200f, width(Panels.NOTEBOOKS), 0.5f)
        // Home takes the saved width out (the default is used); saving keeps the unknown id.
        waitSaved { Panels.NOTEBOOKS !in it }
        assertEquals(mapOf(Panels.CALENDAR_SIDE to 444, "mystery" to 123), saved())
        onNodeWithTag("divider-${Panels.NOTEBOOKS}").performKeyInput { pressKey(Key.DirectionRight) }
        settle(next)
        waitSaved { it[Panels.NOTEBOOKS] == 216 }
        assertEquals(mapOf(Panels.CALENDAR_SIDE to 444, Panels.NOTEBOOKS to 216, "mystery" to 123), saved())
    }

    // 16.6: an options.json from before pane widths, or with bad ones, reads cleanly: what can't be read is left out.
    @Test
    fun oldOrBadPaneWidthsReadCleanly() {
        val dir = Files.createTempDirectory("hub-frame").toFile().also { folders += it }
        val file = File(dir, "options.json")
        val options = Options(dir).also { closing += it }
        file.writeText("""{"startIn": "tasks", "collapsedNotebooks": ["0a"]}""")
        assertEquals(AppSettings(startIn = Section.Tasks, collapsedNotebooks = setOf("0a")), readSettings(options))
        file.writeText("""{"startIn": "tasks", "paneWidths": "wide"}""")
        assertEquals(AppSettings(startIn = Section.Tasks), readSettings(options))
        file.writeText("""{"paneWidths": {"a": "300", "b": -5, "c": 300.4, "d": null, "e": [1], "f": 1e9, "g": true, "h": 0}}""")
        assertEquals(mapOf("c" to 300), readSettings(options).paneWidths)
    }

    // 16.2 review: a device's name as the hub shows it: control, format and separator characters (Cc, Cf, Zl, Zp:
    // bidi controls, zero-width marks, tags, line breaks) are taken out, the rest trimmed, "Device" if empty.
    @Test
    fun deviceNamesAreCleanedForShowing() {
        assertEquals("X4 Pro", shownDeviceName("X4 Pro"))
        assertEquals("X4 Pro", shownDeviceName("  X4\u200B Pro\n "))
        assertEquals("evil.exe", shownDeviceName("\u202Eevil.exe\u202C"))
        assertEquals("ab", shownDeviceName("a\u2066\u2067\u2068\u2069\u200E\u200F\u061Cb"))
        assertEquals("ab", shownDeviceName("a\u0000\u0007\u001B\u007F\u0085\tb"))
        assertEquals("X4 Pro", shownDeviceName("X4\u2028 Pro\u2029")) // line and paragraph separators (Zl, Zp)
        assertEquals("ab", shownDeviceName("a${String(Character.toChars(0xE0041))}b")) // a tag character, outside the BMP
        assertEquals("Café \uD83D\uDCD6", shownDeviceName("Café \uD83D\uDCD6"))
        assertEquals("Device", shownDeviceName(""))
        assertEquals("Device", shownDeviceName(" \u202E\u200B\t "))
    }

    // Spec "Sync badge" (16.1): a waiting device marks Sync, and Sync now becomes the accent button naming it; none
    // waiting greys Sync now with the hint as its tooltip (no hint text in the toolbar). The status bar names the
    // device with a dot.
    @Test
    fun syncBadge() = frameStyles { skin ->
        val model = model()
        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Sync-badge", useUnmergedTree = true).assertDoesNotExist()
        onNodeWithTag("sync-hint").assertDoesNotExist()
        onNodeWithTag("tool-sync").assertIsNotEnabled()
            .assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, SYNC_NOW_HINT))
            .assertTextEquals("Sync now")
        onNodeWithTag("status-sync").assertTextEquals("No device waiting")
        onNodeWithTag("status-sync-dot", useUnmergedTree = true).assertDoesNotExist()
        model.waitingDevices = listOf("X4 Pro")
        waitForIdle()
        onNodeWithTag("section-Sync-badge", useUnmergedTree = true).assertIsDisplayed()
        onNodeWithTag("tool-sync").assertIsEnabled().assertTextEquals("Sync now", "\u00b7 X4 Pro waiting")
        onNodeWithTag("status-sync").assertTextEquals("X4 Pro waiting")
        onNodeWithTag("status-sync-dot", useUnmergedTree = true).assertIsDisplayed()
        model.lastSync = "09:12"
        waitForIdle()
        onNodeWithTag("status-sync").assertTextEquals("X4 Pro waiting \u00b7 last sync 09:12")
        model.waitingDevices = listOf("Emulator", "X4 Pro")
        waitForIdle()
        onNodeWithTag("tool-sync").assertTextEquals("Sync now", "\u00b7 2 devices waiting")
        onNodeWithTag("status-sync").assertTextEquals("2 devices waiting \u00b7 last sync 09:12")
        // Sync now runs from the toolbar, the menu and F9.
        var asked = 0
        model.onSyncNow = { asked++ }
        onNodeWithTag("tool-sync").performClick()
        assertEquals(1, asked)
        model.syncingWith = "X4 Pro"
        model.syncRunning = true
        waitForIdle()
        onNodeWithTag("status-state").assertTextEquals("Sync running: editing waits")
        onNodeWithTag("status-sync").assertTextEquals("Syncing with X4 Pro \u00b7 last sync 09:12")
        model.syncingWith = null
        waitForIdle()
        onNodeWithTag("status-sync").assertTextEquals("Syncing \u00b7 last sync 09:12")
        model.syncRunning = false
        model.waitingDevices = emptyList()
        waitForIdle()
        onNodeWithTag("tool-sync").assertIsNotEnabled().assertTextEquals("Sync now")
        onNodeWithTag("status-sync-dot", useUnmergedTree = true).assertDoesNotExist()
    }

    // 16.1: the accent Sync now is drawn on the accent fill only while a device waits.
    @Test
    fun syncNowIsTheAccentButtonOnlyWhileADeviceWaits() = frameStyles { skin ->
        val model = model()
        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
        settle(model)
        val accent = accentFillFor(skin.colors)
        fun accentPixels(): Int {
            val m = onNodeWithTag("tool-sync").captureToImage().toPixelMap()
            return (0 until m.width).sumOf { x -> (0 until m.height).count { y -> m[x, y] == accent } }
        }
        assertEquals(0, accentPixels(), "greyed: no accent fill")
        model.waitingDevices = listOf("X4 Pro")
        waitForIdle()
        val m = onNodeWithTag("tool-sync").captureToImage().toPixelMap()
        assertTrue(accentPixels() > m.width * m.height / 2, "waiting: the accent fill")
    }

    // 16.1 review: a long device name is cut short, so the toolbar stays one row with every button showing; the
    // whole name stays in Sync now's text (what a screen reader says).
    @Test
    fun aLongDeviceNameKeepsTheToolbarOnOneRow() {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = Size(960f, 600f)) {
                    val model = model()
                    setContent { HubTheme(skin = skin) { HubApp(model) {} } }
                    settle(model)
                    val before = onNodeWithTag("toolbar").getBoundsInRoot()
                    val name = "Living room reader with a very long name that goes on and on"
                    assertEquals(60, name.length)
                    model.waitingDevices = listOf(name)
                    waitForIdle()
                    val bar = onNodeWithTag("toolbar").getBoundsInRoot()
                    assertEquals(before.bottom - before.top, bar.bottom - bar.top, "the toolbar's height")
                    val sync = onNodeWithTag("tool-sync").assertIsDisplayed().assertTextEquals("Sync now", "\u00b7 $name waiting").getBoundsInRoot()
                    assertTrue(sync.right <= bar.right, "Sync now fits")
                    for (t in listOf("tool-new", "tool-delete", "tool-copy", "private-toggle", "tool-today")) {
                        val b = onNodeWithTag(t).assertIsDisplayed().getBoundsInRoot()
                        assertEquals(sync.top, b.top, "$t on the same row")
                        assertTrue(b.right <= sync.left, "$t left of Sync now")
                    }
                }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    // 16.1 (D1): Sync sits at the foot of the icon bar, below Notes with space between; in a short window it
    // follows Notes and the bar scrolls.
    @Test
    fun syncSitsAtTheFootOfTheIconBar() {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            for (high in listOf(800f, 420f)) {
                try {
                    runSkikoComposeUiTest(size = Size(1100f, high)) {
                        val model = model()
                        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
                        settle(model)
                        val notes = onNodeWithTag("section-Notes").getBoundsInRoot()
                        val sync = onNodeWithTag("section-Sync").getBoundsInRoot()
                        val status = onNodeWithTag("status-bar").getBoundsInRoot()
                        assertTrue(sync.top >= notes.bottom, "Sync is below Notes")
                        if (high == 800f) {
                            assertTrue(sync.top - notes.bottom > 100.dp, "space between: ${sync.top - notes.bottom}")
                            assertTrue(sync.bottom <= status.top && status.top - sync.bottom < 24.dp, "at the foot: ${status.top - sync.bottom}")
                        } else {
                            onNodeWithTag("section-Sync").performScrollTo().performClick()
                            settle(model)
                            assertEquals(Section.Sync, model.section)
                        }
                    }
                } catch (e: Throwable) {
                    throw AssertionError("In the ${skin.style} style at $high high: ${e.message}", e)
                }
            }
        }
    }

    // 16.1: the icon bar and Sync now have a role and a name, as the dialogs' controls do (15.11).
    @Test
    fun theFrameControlsHaveARoleAndAName() = frameStyles { skin ->
        val model = model()
        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
        settle(model)
        model.waitingDevices = listOf("X4 Pro")
        waitForIdle()
        for (s in Section.entries) {
            onNodeWithTag("section-${s.name}").assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, UiRole.Tab))
                .assertTextContains(s.label)
        }
        onNodeWithTag("tool-sync").assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, UiRole.Button))
        val check = controlProblems("toolbar")
        assertTrue(check.visited >= 6, "only ${check.visited} toolbar controls seen")
        assertTrue(check.problems.isEmpty(), check.problems.joinToString("\n"))
    }

    @Test
    fun everyMenuItemReachesItsAction() = frameStyles { skin -> menuActions(skin, frame = null) }

    // 14.8: with the custom frame the menus sit in the title bar and still reach every action.
    @Test
    fun everyMenuItemReachesItsActionFromTheTitleBar() {
        for (skin in listOf(NativeLightSkin, NativeDarkSkin)) {
            runSkikoComposeUiTest(size = F_WINDOW) { menuActions(skin, CustomFrame(FakeControls())) }
        }
    }

    private fun ComposeUiTest.menuActions(skin: Skin, frame: CustomFrame?) {
        val model = model()
        val files = FakeFiles()
        var exited = false
        var firewall = false
        val opts = AppOptions(null).also { closing += it }
        setContent {
            CompositionLocalProvider(LocalClipboardManager provides clipboard) {
                HubTheme(skin = skin) { HubApp(model, files, opts, onFirewallNote = { firewall = true }, onExit = { exited = true }, frame = frame) { } }
            }
        }
        settle(model)
        val notes = store.itemsWithRole(Role.NOTE).size

        // File
        menu(model, "file", "new")
        assertEquals(notes + 1, store.itemsWithRole(Role.NOTE).size)
        menu(model, "file", "backup")
        assertEquals(listOf("save"), files.asked)
        menu(model, "file", "restore")
        onNodeWithTag("restore-dialog").assertIsDisplayed()
        onNodeWithTag("restore-cancel").performClick()
        settle(model)
        menu(model, "file", "exit")
        assertTrue(exited)

        // Edit: Cut, Copy, Paste and Delete act on items (16.11); Select all is the text box's own.
        open(model, Section.Notes, "Fence posts")
        menu(model, "edit", "copy")
        assertEquals("Fence posts", copied)
        val fence = model.selected!!.id
        menu(model, "edit", "delete")
        assertNull(store.itemsWithRole(Role.NOTE).firstOrNull { it == fence })
        onNodeWithTag("menu-edit").performClick()
        waitForIdle()
        for (off in listOf("cut", "select-all")) onNodeWithTag("menu-edit-$off").assertIsNotEnabled()
        onNodeWithTag("menu-edit").performClick() // closes it
        settle(model)
        copied = "Pasted note\nIts body"
        menu(model, "edit", "paste")
        assertEquals("Pasted note", model.selected?.title)
        val pasted = model.selected!!.id
        assertEquals("Its body", store.item(pasted)!!.body)
        menu(model, "edit", "cut")
        assertEquals("Pasted note", copied)
        assertNotNull(store.item(pasted)!!.trashedAt)
        menu(model, "edit", "find")
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "note-lookup" }

        // View
        menu(model, "view", "day")
        assertEquals(Section.Calendar, model.section)
        assertEquals(CalendarView.Day, model.calendarView)
        menu(model, "view", "week")
        assertEquals(CalendarView.Week, model.calendarView)
        menu(model, "view", "month")
        assertEquals(CalendarView.Month, model.calendarView)
        menu(model, "view", "year")
        assertEquals(CalendarView.Year, model.calendarView)
        assertTrue(opts.settings.detailsPanes)
        onNodeWithTag("menu-view").performClick()
        waitForIdle()
        onNodeWithTag("menu-view-details").assertIsNotEnabled() // 15.9 review: Tasks and Contacts only
        onNodeWithTag("menu-view").performClick()
        settle(model)
        model.show(Section.Tasks)
        settle(model)
        menu(model, "view", "details")
        assertFalse(opts.settings.detailsPanes)
        onNodeWithTag("menu-view").performClick()
        waitForIdle()
        onNodeWithTag("menu-view-private").assertIsNotEnabled() // no PIN: always shown
        onNodeWithTag("menu-view").performClick()
        settle(model)

        // Tools
        menu(model, "tools", "pin")
        onNodeWithTag("pin-dialog").assertIsDisplayed()
        onNodeWithTag("pin-cancel").performClick()
        settle(model)
        menu(model, "tools", "notebooks")
        assertEquals(Section.Notes, model.section)
        onNodeWithTag("notebook-new").assertIsDisplayed()
        menu(model, "tools", "options")
        onNodeWithTag("options").assertIsDisplayed()
        onNodeWithTag("options-cancel").performClick()
        settle(model)

        // Sync
        onNodeWithTag("menu-sync").performClick()
        waitForIdle()
        onNodeWithTag("menu-sync-sync-now").assertIsNotEnabled()
        onNodeWithTag("menu-sync").performClick()
        settle(model)
        menu(model, "sync", "pair")
        assertEquals(Section.Sync, model.section)
        model.show(Section.Notes)
        settle(model)
        menu(model, "sync", "page")
        assertEquals(Section.Sync, model.section)

        // Help
        menu(model, "help", "about")
        onNodeWithTag("about").assertIsDisplayed()
        onNodeWithTag("about-ok").performClick()
        settle(model)
        menu(model, "help", "firewall")
        assertTrue(firewall)
    }

    @Test
    fun toolbarButtonsReachTheirActions() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme { HubApp(model) {} } } }
        settle(model)
        val tasks = store.itemsWithRole(Role.TASK).size
        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        onNodeWithTag("tool-delete").assertIsNotEnabled() // nothing picked
        onNodeWithTag("tool-new").performClick()
        settle(model)
        onNodeWithTag("task-window").assertIsDisplayed() // the new task opens in its window, as a draft
        assertEquals(tasks, store.itemsWithRole(Role.TASK).size)
        onNodeWithTag("task-window-cancel").performClick()
        settle(model)
        assertEquals(tasks, store.itemsWithRole(Role.TASK).size) // Cancel leaves nothing (review L8)
        open(model, Section.Tasks, "Order gravel")
        onNodeWithTag("tool-copy").performClick()
        assertEquals("Order gravel", copied)
        val gravel = model.selected!!.id
        onNodeWithTag("tool-delete").performClick()
        settle(model)
        assertNull(store.itemsWithRole(Role.TASK).firstOrNull { it == gravel })
        onNodeWithTag("tool-today").assertIsNotEnabled()
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        model.showCalendar(date = 20270301)
        settle(model)
        onNodeWithTag("tool-today").performClick()
        settle(model)
        assertEquals(20270105, model.calendarDate)
    }

    // Spec "Chosen start screen" and "Default start", and every option saved.
    @Test
    fun optionsAreSavedAndTheStartScreenHonoured() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val options = Options(folder).also { closing += it }
        assertEquals(Section.Agenda, readSettings(options).startIn) // "Default start"
        val opts = AppOptions(options, readSettings(options)).also { closing += it }
        setContent { HubTheme { HubApp(model, options = opts) {} } }
        settle(model)
        menu(model, "tools", "options")
        onNodeWithTag("options-start").performClick()
        onNodeWithTag("options-start-3").performClick() // Tasks
        onNodeWithTag("options-details").performClick()
        onNodeWithTag("options-page-1").performClick()
        waitForIdle()
        onNodeWithTag("options-back-down").performClick()
        onNodeWithTag("options-back-down").performClick()
        onNodeWithTag("options-ahead-down").performClick()
        onNodeWithTag("options-cat-tasks-none").performClick()
        onNodeWithTag("options-page-2").performClick()
        waitForIdle()
        onNodeWithTag("options-sync-auto").performClick()
        onNodeWithTag("options-ok").performClick()
        settle(model)
        onNodeWithTag("options").assertDoesNotExist()

        val saved = readSettings(options)
        assertEquals(Section.Tasks, saved.startIn)
        assertFalse(saved.detailsPanes)
        assertEquals(5, saved.agenda.daysBack)
        assertEquals(6, saved.agenda.daysAhead)
        assertEquals(AgendaCategories(none = true), saved.agenda.categories[AgendaKind.Tasks])
        assertFalse(saved.syncAutomatically) // on by default; the click turned it off
        assertEquals(saved, opts.settings)
        // The Agenda follows the new reach at once.
        model.show(Section.Agenda)
        settle(model)
        assertEquals(12, model.agendaDays.size)

        // "Chosen start screen": the next start opens on Tasks.
        val next = AppModel(store, Any(), today = { 20270105 }, start = readSettings(options).startIn).also { models += it }
        next.windowShown()
        next.awaitIdle()
        assertEquals(Section.Tasks, next.section)
    }

    @Test
    fun cancelKeepsEveryOption() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val options = Options(folder).also { closing += it }
        val opts = AppOptions(options).also { closing += it }
        setContent { HubTheme { HubApp(model, options = opts) {} } }
        settle(model)
        menu(model, "tools", "options")
        onNodeWithTag("options-start").performClick()
        onNodeWithTag("options-start-4").performClick()
        onNodeWithTag("options-cancel").performClick()
        settle(model)
        assertEquals(AppSettings(), opts.settings)
        assertFalse(File(folder, "options.json").exists())
    }

    // The Skin list (moved from task 1.3): built-in skins, then the folders found, with Refresh.
    @Test
    fun skinListOffersFoundSkins() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val options = Options(folder).also { closing += it }
        val skins = SkinController(folder, options).also { closing += AutoCloseable { it.close() } }
        skins.start()
        skins.awaitIdle()
        setContent { HubTheme { HubApp(model, options = AppOptions(options).also { closing += it }, skins = skins) {} } }
        settle(model)
        menu(model, "tools", "options")
        onNodeWithTag("options-skin-3").assertDoesNotExist()
        File(skinsFolder(folder), "Ocean").apply { mkdirs(); File(this, "skin.json").writeText("""{"base":"light"}""") }
        onNodeWithTag("options-skin-refresh").performClick()
        skins.awaitIdle()
        waitForIdle()
        onNodeWithTag("options-skin-3").assertTextContains("Ocean", substring = true)
        onNodeWithTag("options-skin-3").performClick()
        onNodeWithTag("options-ok").performClick()
        skins.awaitIdle()
        settle(model)
        assertEquals(SkinChoice.User("Ocean"), skins.choice)
        val json = kotlinx.serialization.json.Json.parseToJsonElement(File(folder, "options.json").readText()) as JsonObject
        assertEquals(JsonPrimitive("user:Ocean"), json["skin"])
    }

    private class FakeControls : WindowControls {
        override var maximised by mutableStateOf(false)
        val calls = ArrayList<String>()
        override fun minimise() { calls += "minimise" }
        override fun toggleMaximise() { calls += "maximise"; maximised = !maximised }
        override fun close() { calls += "close" }
    }

    // 14.8: the custom frame puts the menus in our title bar and its buttons drive the window;
    // the normal frame keeps the menu bar row and has no title bar.
    @Test
    fun theFrameDecidesWhereTheMenusGo() {
        for (skin in listOf(NativeLightSkin, NativeDarkSkin)) runSkikoComposeUiTest(size = F_WINDOW) {
            val model = model()
            val controls = FakeControls()
            var custom by mutableStateOf(true)
            setContent { HubTheme(skin = skin) { HubApp(model, frame = if (custom) CustomFrame(controls) else null) { } } }
            settle(model)
            val inTitle = hasTestTag("menu-bar") and hasAnyAncestor(hasTestTag("title-bar"))
            onNode(inTitle).assertIsDisplayed()
            onNodeWithTag("title-bar-title").assertTextEquals(APP_TITLE)
            for (part in listOf("drag", "minimise", "maximise", "close")) onNodeWithTag("title-bar-$part").assertIsDisplayed()
            // The title bar is the top row, the toolbar right under it.
            val bar = onNodeWithTag("title-bar").getBoundsInRoot()
            assertEquals(0f, bar.top.value)
            assertEquals(40f, (bar.bottom - bar.top).value)
            assertTrue(onNodeWithTag("tool-new").getBoundsInRoot().top >= bar.bottom)
            onNodeWithTag("title-bar-minimise").performClick()
            onNodeWithTag("title-bar-maximise").assertContentDescriptionEquals("Maximise").performClick()
            onNodeWithTag("title-bar-maximise").assertContentDescriptionEquals("Restore").performClick()
            onNodeWithTag("title-bar-close").performClick()
            assertEquals(listOf("minimise", "maximise", "maximise", "close"), controls.calls)
            assertFalse(controls.maximised)

            custom = false
            settle(model)
            onNodeWithTag("title-bar").assertDoesNotExist()
            onNodeWithTag("menu-bar").assertIsDisplayed()
            assertEquals(0f, onNodeWithTag("menu-bar").getBoundsInRoot().top.value)
        }
    }

    // 14.6: on Windows the list offers Native after Dark, before the skin folders; elsewhere it doesn't.
    @Test
    fun nativeIsListedOnlyOnWindows() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val options = Options(folder).also { closing += it }
        File(skinsFolder(folder), "Ocean").apply { mkdirs(); File(this, "skin.json").writeText("""{"base":"light"}""") }
        var windows by mutableStateOf(true)
        val make = { w: Boolean -> SkinController(folder, options, readLook = { SystemLook.None }, windows = w).also { closing += AutoCloseable { it.close() }; it.start(); it.refresh(); it.awaitIdle() } }
        val onWindows = make(true)
        val elsewhere = make(false)
        setContent { HubTheme { HubApp(model, options = AppOptions(options).also { closing += it }, skins = if (windows) onWindows else elsewhere) {} } }
        settle(model)
        menu(model, "tools", "options")
        // Nothing saved: Native is picked.
        onNodeWithTag("options-skin-3").assertTextContains("Native").assertIsSelected()
        onNodeWithTag("options-skin-4").assertTextContains("Ocean", substring = true)
        onNodeWithTag("options-skin-5").assertDoesNotExist()
        onNodeWithTag("options-cancel").performClick()
        settle(model)

        windows = false
        settle(model)
        menu(model, "tools", "options")
        onNodeWithTag("options-skin-0").assertIsSelected()
        onNodeWithTag("options-skin-3").assertTextContains("Ocean", substring = true)
        onNodeWithTag("options-skin-4").assertDoesNotExist()
        onAllNodesWithText("Native").assertCountEquals(0)
    }

    @Test
    fun onlyTheNativeSkinHasAMinimumWindowSize() {
        assertEquals(Dimension(960, 600), minimumWindowSize(NativeLightSkin))
        assertEquals(Dimension(960, 600), minimumWindowSize(NativeDarkSkin))
        assertNull(minimumWindowSize(LightSkin))
        assertNull(minimumWindowSize(DarkSkin))
        // A small or scaled screen (1366 x 768 at 150 %, less the taskbar) cuts the minimum down.
        assertEquals(Dimension(910, 464), fitToScreen(Dimension(960, 600), Dimension(910, 464)))
        assertEquals(Dimension(960, 600), fitToScreen(Dimension(960, 600), Dimension(1920, 1032)))
        assertEquals(Dimension(960, 600), fitToScreen(Dimension(960, 600), null))
    }

    // The shortcuts not covered by AgendaPanelTest (Enter, Ctrl+E, Delete, Ctrl+T, Alt+Left / Right).
    @Test
    fun shortcuts() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val opts = AppOptions(null).also { closing += it }
        setContent { HubTheme { HubApp(model, options = opts) {} } }
        settle(model)
        val notes = store.itemsWithRole(Role.NOTE).size
        keys(model, ctrl = true, key = Key.N)
        assertEquals(notes + 1, store.itemsWithRole(Role.NOTE).size)
        // Ctrl+D shows and hides the details pane on Tasks and Contacts only (15.9 review).
        keys(model, ctrl = true, key = Key.D)
        assertTrue(opts.settings.detailsPanes)
        model.show(Section.Contacts)
        settle(model)
        onNodeWithTag("divider-${Panels.CONTACT_DETAILS}").assertExists()
        keys(model, ctrl = true, key = Key.D)
        assertFalse(opts.settings.detailsPanes)
        // The details pane's divider goes with it, and comes back (16.6 review).
        onNodeWithTag("divider-${Panels.CONTACT_DETAILS}").assertDoesNotExist()
        keys(model, ctrl = true, key = Key.D)
        assertTrue(opts.settings.detailsPanes)
        onNodeWithTag("divider-${Panels.CONTACT_DETAILS}").assertExists()
        model.show(Section.Notes)
        settle(model)
        keys(model, ctrl = true, key = Key.F)
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "note-lookup" } // Find (16.12)
        keys(model, key = Key.F9)
        assertEquals(SYNC_NOW_HINT, model.editError)
        keys(model, ctrl = true, key = Key.Seven)
        assertEquals(Section.Sync, model.section)
        // Not while a window is over the frame.
        menu(model, "tools", "options")
        keys(model, ctrl = true, key = Key.Four)
        assertEquals(Section.Sync, model.section)
    }

    // Start in offers the apps, not the Sync page; a saved "sync" reads as the Agenda.
    @Test
    fun startInLeavesOutTheSyncPage() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val options = Options(folder).also { closing += it }
        setContent { HubTheme { HubApp(model, options = AppOptions(options).also { closing += it }) {} } }
        settle(model)
        menu(model, "tools", "options")
        onNodeWithTag("options-start").performClick()
        onNodeWithTag("options-start-4").assertTextEquals("Notes")
        onNodeWithTag("options-start-5").assertTextEquals("Projects")
        onNodeWithTag("options-start-6").assertDoesNotExist()
        onNodeWithTag("options-start-4").performClick()
        onNodeWithTag("options-cancel").performClick()
        settle(model)
        options.set(OPTION_START, JsonPrimitive("sync"))
        assertEquals(Section.Agenda, readSettings(options).startIn)
    }

    // Delete, Ctrl+C, Enter and Ctrl+E act on a hosted screen's selection.
    @Test
    fun selectionKeysOnTheHostedScreens() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme { HubApp(model) {} } } }
        settle(model)
        open(model, Section.Tasks, "Order gravel")
        val gravel = model.selected!!.id
        keys(model, ctrl = true, key = Key.C)
        assertEquals("Order gravel", copied)
        // On Tasks, Enter and Ctrl+E open the picked task's edit window (redesign group 5).
        keys(model, key = Key.Enter)
        assertEquals(gravel, model.itemWindow?.item?.id)
        onNodeWithTag("task-window-cancel").performClick()
        settle(model)
        keys(model, ctrl = true, key = Key.E)
        assertEquals(gravel, model.itemWindow?.item?.id)
        onNodeWithTag("task-window-cancel").performClick()
        settle(model)
        assertEquals(gravel, model.selected?.id)
        keys(model, key = Key.Delete)
        assertNotNull(store.item(gravel)!!.trashedAt)
    }

    // While a text box has the focus, Alt+arrows, Ctrl+D, Delete and Enter are its own; Ctrl+number still switches.
    @Test
    fun frameKeysWaitWhileTyping() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val opts = AppOptions(null).also { closing += it }
        setContent { HubTheme { HubApp(model, options = opts) {} } }
        settle(model)
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        val date = model.calendarDate
        model.show(Section.Notes)
        settle(model)
        onNodeWithTag("row-Fence posts").performClick()
        settle(model)
        val fence = model.selected!!.id
        onNodeWithTag("title").requestFocus()
        waitForIdle()
        onNodeWithTag("title").performKeyInput {
            withKeyDown(Key.CtrlLeft) { pressKey(Key.D) }
            pressKey(Key.Delete)
            pressKey(Key.Enter)
        }
        settle(model)
        assertTrue(opts.settings.detailsPanes)
        assertNull(store.item(fence)!!.trashedAt)
        // Ctrl+2 still switches from inside the text box.
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Two) } }
        settle(model)
        assertEquals(Section.Calendar, model.section)
        assertEquals(date, model.calendarDate)
        // In the event window the frame's keys are off; once it closes, Alt+Right moves the Calendar.
        val merchant = store.itemsWithRole(Role.EVENT).first { store.item(it)!!.title == "Builders' merchant" }
        model.openItem(merchant)
        settle(model)
        val day = model.calendarDate
        onNodeWithTag("event-title").requestFocus()
        waitForIdle()
        onNodeWithTag("event-title").performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionRight) } }
        settle(model)
        assertEquals(day, model.calendarDate)
        onRoot().performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Three) } }
        settle(model)
        assertEquals(Section.Calendar, model.section)
        onNodeWithTag("event-window-cancel").performClick()
        settle(model)
        // Typing in the side panel's Look up keeps Alt+Right too.
        onNodeWithTag("side-lookup").requestFocus()
        waitForIdle()
        onNodeWithTag("side-lookup").performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionRight) } }
        settle(model)
        assertEquals(day, model.calendarDate)
        onNodeWithTag("section-Calendar").requestFocus()
        waitForIdle()
        onRoot().performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionRight) } }
        settle(model)
        assertNotEquals(day, model.calendarDate)
    }

    // Keys typed in a text box stay there: Delete edits the text, the item stays.
    @Test
    fun textBoxesKeepTheirKeys() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        open(model, Section.Notes, "Fence posts")
        val fence = model.selected!!.id
        onNodeWithTag("title").requestFocus()
        onNodeWithTag("title").performTextInput("!")
        onNodeWithTag("title").performKeyInput {
            pressKey(Key.MoveHome)
            pressKey(Key.Delete)
            pressKey(Key.Enter)
            withKeyDown(Key.CtrlLeft) { pressKey(Key.A) }
        }
        settle(model)
        assertNotNull(store.item(fence))
        assertNull(store.item(fence)!!.trashedAt)
        assertEquals(Section.Notes, model.section)
        assertEquals(fence, model.selected?.id)
        onNodeWithTag("title").assertIsEnabled()
    }

    /** Runs [block] in the Classic and the Native (Fluent) style. */
    // 16.10: Options, About, the PIN dialogs and Restore are dialog cards on the window's dialog layer:
    // 640 dp wide (480 dp for About and PIN), titled, every control with a role and a name, and Escape
    // closes them.
    @Test
    fun theOtherDialogsAreDialogCards() = frameStyles { skin ->
        val model = model()
        setContent { HubTheme(skin = skin) { HubApp(model, FakeFiles()) {} } }
        settle(model)
        for ((path, want) in listOf(
            listOf("tools", "options", "options") to DIALOG_WIDTH, listOf("help", "about", "about") to SMALL_DIALOG_WIDTH,
            listOf("tools", "pin", "pin-dialog") to SMALL_DIALOG_WIDTH, listOf("file", "restore", "restore-dialog") to DIALOG_WIDTH,
        )) {
            val (menuId, entry, tag) = path
            menu(model, menuId, entry)
            onNodeWithTag(tag).assertIsDisplayed()
            val width = with(density) { onNodeWithTag(tag).fetchSemanticsNode().size.width.toDp().value }
            assertEquals(want, width, 0.5f, "$tag width")
            onNodeWithTag("$tag-title").assertIsDisplayed()
            onNodeWithTag("$tag-footer").assertIsDisplayed()
            // No popup: the card is on the window's own layer.
            assertEquals(1, onAllNodes(isRoot()).fetchSemanticsNodes().size, tag)
            val pages = if (tag == "options") 3 else 1
            for (page in 0 until pages) {
                if (pages > 1) {
                    onNodeWithTag("options-page-$page").performClick()
                    waitForIdle()
                }
                val check = controlProblems(tag)
                assertTrue(check.visited >= 2 && check.problems.isEmpty(), "$tag $page: " + check.problems.joinToString())
            }
            onNodeWithTag(tag).performKeyInput { pressKey(Key.Escape) }
            settle(model)
            onNodeWithTag(tag).assertDoesNotExist()
        }
        // The PIN dialog's focus starts in its first box.
        menu(model, "tools", "pin")
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "pin-new" }
        onNodeWithTag("pin-cancel").performClick()
        settle(model)
    }

    // 16.10: Options' pages as groups: Start in a dropdown, the skins with Refresh in their header, and the
    // Agenda's categories as toggle chips with a tick when on.
    @Test
    fun optionsPagesAreGroups() = frameStyles { skin ->
        val model = model()
        setContent { HubTheme(skin = skin) { HubApp(model, options = AppOptions(null).also { closing += it }, onFirewallNote = {}) {} } }
        settle(model)
        menu(model, "tools", "options")
        for (group in listOf("options-start-group", "options-skin-group", "options-details-group")) onNodeWithTag(group).assertIsDisplayed()
        onNodeWithTag("options-start").assertTextContains("Agenda", substring = true)
        val title = onNodeWithTag("options-skin-group-title").getBoundsInRoot()
        val refresh = onNodeWithTag("options-skin-refresh").getBoundsInRoot()
        assertTrue(refresh.left > title.left && refresh.top < title.bottom, "Refresh at the right of the Skin header")
        onNodeWithTag("options-page-1").performClick()
        waitForIdle()
        onNodeWithTag("options-reach").assertIsDisplayed()
        val chip = onNodeWithTag("options-cat-tasks-none")
        chip.assertIsOff()
        chip.performClick()
        waitForIdle()
        chip.assertIsOn()
        onNodeWithTag("options-cancel").performClick()
        settle(model)
    }

    // 16.10: a dialog opened from a page button gives it the focus back (Restore... on the Sync page), after
    // Cancel and after Escape.
    @Test
    fun restoreGivesTheFocusBackToItsButton() = frameStyles { skin ->
        val model = model()
        setContent { HubTheme(skin = skin) { HubApp(model, FakeFiles()) {} } }
        settle(model)
        model.show(Section.Sync)
        settle(model)
        onNodeWithTag("restore").performScrollTo().performClick()
        settle(model)
        onNodeWithTag("restore-dialog").assertIsDisplayed()
        onNodeWithTag("restore-cancel").performClick()
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "restore" }
        onNodeWithTag("restore").performClick()
        settle(model)
        onNodeWithTag("restore-dialog").performKeyInput { pressKey(Key.Escape) }
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "restore" }
        onNodeWithTag("restore-dialog").assertDoesNotExist()
    }

    // 16.11: the toolbar's order, New, Delete | Cut, Copy, Paste | Find | Private | Today.
    @Test
    fun theToolbarHasCutPasteAndFindInOrder() = frameStyles { skin ->
        val model = model()
        setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme(skin = skin) { HubApp(model) {} } } }
        settle(model)
        val order = listOf("tool-new", "tool-delete", "tool-cut", "tool-copy", "tool-paste", "tool-find", "private-toggle", "tool-today")
        val lefts = order.map { onNodeWithTag(it).getBoundsInRoot().left }
        assertEquals(lefts.sorted(), lefts, "toolbar order")
        val top = onNodeWithTag("tool-new").getBoundsInRoot().top
        for (t in order) assertEquals(top, onNodeWithTag(t).getBoundsInRoot().top, t)
        onNodeWithTag("tool-find").assertIsEnabled()
        val check = controlProblems("toolbar")
        assertTrue(check.visited >= 9 && check.problems.isEmpty(), check.problems.joinToString())
        // Paste works on Tasks and Notes only.
        onNodeWithTag("tool-paste").assertIsEnabled() // Notes
        for (section in listOf(Section.Agenda, Section.Calendar, Section.Contacts, Section.Sync)) {
            model.show(section)
            settle(model)
            onNodeWithTag("tool-paste").assertIsNotEnabled()
        }
        model.show(Section.Contacts)
        settle(model)
        onNodeWithTag("menu-edit").performClick()
        waitForIdle()
        onNodeWithTag("menu-edit-paste").assertIsNotEnabled()
        onNodeWithTag("menu-edit").performClick()
        settle(model)
        // While a sync runs, Cut and Paste wait with the other edits (greyed, as New and Delete).
        model.show(Section.Notes)
        settle(model)
        onNodeWithTag("tool-paste").assertIsEnabled()
        model.syncRunning = true
        settle(model)
        onNodeWithTag("tool-paste").assertIsNotEnabled()
        onNodeWithTag("tool-cut").assertIsNotEnabled()
        model.syncRunning = false
        settle(model)
        onNodeWithTag("tool-paste").assertIsEnabled()
    }

    // 16.11: Cut copies the selected items' text, then moves them to the Trash as Delete does; Paste makes tasks
    // or a note; Ctrl+X and Ctrl+V do the same on a list but stay the text box's own while typing.
    @Test
    @OptIn(androidx.compose.ui.ExperimentalComposeUiApi::class)
    fun cutAndPasteActOnItems() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        // The clipboard text boxes paste from (the items' one is [clipboard]); both read [copied].
        val textClipboard = object : androidx.compose.ui.platform.Clipboard {
            override suspend fun getClipEntry() = androidx.compose.ui.platform.ClipEntry(java.awt.datatransfer.StringSelection(copied ?: ""))
            override suspend fun setClipEntry(clipEntry: androidx.compose.ui.platform.ClipEntry?) {}
            override val nativeClipboard: androidx.compose.ui.platform.NativeClipboard get() = error("no system clipboard in tests")
        }
        setContent {
            CompositionLocalProvider(LocalClipboardManager provides clipboard, androidx.compose.ui.platform.LocalClipboard provides textClipboard) {
                HubTheme { HubApp(model) {} }
            }
        }
        settle(model)
        model.show(Section.Tasks)
        settle(model)
        onNodeWithTag("tool-cut").assertIsNotEnabled() // nothing picked
        val two = model.taskLines.filter { !it.done }.take(2)
        assertEquals(2, two.size)
        model.taskSelection = two.map { it.key }.toSet()
        settle(model)
        onNodeWithTag("tool-cut").performClick()
        settle(model)
        assertEquals(two.joinToString("\n") { it.title }, copied)
        for (t in two) assertNotNull(store.item(t.id)!!.trashedAt, t.title)
        // Paste: a task for each line, in one write.
        val tasks = store.itemsWithRole(Role.TASK).size
        copied = "Milk\nBread"
        onNodeWithTag("tool-paste").performClick()
        settle(model)
        val titles = store.itemsWithRole(Role.TASK).map { store.item(it)!!.title }
        assertEquals(tasks + 2, titles.size)
        assertTrue("Milk" in titles && "Bread" in titles, titles.toString())
        assertTrue(store.itemsWithRole(Role.TASK).none { store.item(it)!!.isPrivate })
        // Ctrl+V on the table pastes again; Ctrl+X cuts the selection.
        copied = "Eggs"
        onNodeWithTag("tasks").performKeyInput { keyDown(Key.CtrlLeft); pressKey(Key.V); keyUp(Key.CtrlLeft) }
        settle(model)
        val eggs = store.itemsWithRole(Role.TASK).firstOrNull { store.item(it)!!.title == "Eggs" }
        assertNotNull(eggs)
        assertEquals("Eggs", model.selected?.title) // the pasted task is picked
        onNodeWithTag("tasks").performKeyInput { keyDown(Key.CtrlLeft); pressKey(Key.X); keyUp(Key.CtrlLeft) }
        settle(model)
        assertNotNull(store.item(eggs)!!.trashedAt)

        // Notes: one note, the first line its title and the rest its body, picked and in Edit.
        model.show(Section.Notes)
        settle(model)
        copied = "Shopping\n- eggs"
        onNodeWithTag("tool-paste").performClick()
        settle(model)
        val shopping = model.selected!!
        assertEquals("Shopping", shopping.title)
        assertEquals("- eggs", store.item(shopping.id)!!.body)
        assertFalse(shopping.isPrivate)
        // In a text box Ctrl+V pastes text, not items.
        val notes = store.itemsWithRole(Role.NOTE).size
        copied = "fence"
        onNodeWithTag("note-lookup").performClick()
        waitForIdle()
        onNodeWithTag("note-lookup").performKeyInput { keyDown(Key.CtrlLeft); pressKey(Key.V); keyUp(Key.CtrlLeft) }
        settle(model)
        assertEquals(notes, store.itemsWithRole(Role.NOTE).size)
        onNodeWithTag("note-lookup").assertTextContains("fence", substring = true)
    }

    // 16.11: Cut is refused where Delete is: a birthday line on the Agenda copies nothing and deletes nothing.
    @Test
    fun cutOnABirthdayLineIsRefused() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val ann = Item(title = "Ann", firstName = "Ann", roles = Role.CONTACT, birthday = 19800105)
        assertTrue(store.createItem(ann))
        model.reload()
        setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme { HubApp(model) {} } } }
        settle(model)
        model.show(Section.Agenda)
        settle(model)
        val row = model.agendaDays.flatMap { d -> d.rows.orEmpty().map { d.date to it } }.first { it.second.kind == AgendaEntry.Kind.Birthday }
        onNodeWithTag("agenda-row-${row.first}-${row.second.title}").performClick()
        settle(model)
        copied = "before"
        onNodeWithTag("tool-cut").assertIsEnabled().performClick() // enabled as Delete is, then refused
        settle(model)
        assertEquals("before", copied)
        assertNull(store.item(ann.id)!!.trashedAt)
        assertEquals("Open the contact to change a birthday or anniversary", model.editError)
    }

    // 16.12: Ctrl+F, the toolbar's Find and Edit > Find... put the focus in the screen's search box with its text
    // selected, so typing replaces it (Notes, Contacts, Calendar, Tasks); greyed on the Sync page.
    @Test
    fun findGoesToTheScreensSearchBox() = frameStyles { skin ->
        val model = model()
        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
        settle(model)
        fun ctrlF() = onRoot().performKeyInput { keyDown(Key.CtrlLeft); pressKey(Key.F); keyUp(Key.CtrlLeft) }
        for ((section, box, how) in listOf(
            Triple(Section.Notes, "note-lookup", "keys"), Triple(Section.Contacts, "contact-lookup", "keys"),
            Triple(Section.Calendar, "side-lookup", "toolbar"), Triple(Section.Tasks, "task-lookup", "menu"),
        )) {
            model.show(section)
            settle(model)
            onNodeWithTag(box).performTextInput("old")
            settle(model)
            // Somewhere else first: the window has the keys.
            onNodeWithTag("section-${section.name}").performClick()
            settle(model)
            when (how) {
                "keys" -> ctrlF()
                "toolbar" -> onNodeWithTag("tool-find").performClick()
                else -> menu(model, "edit", "find")
            }
            settle(model)
            waitUntil(timeoutMillis = 5_000) { focusedTag() == box }
            // The text is selected: what is typed replaces it.
            onNode(isFocused()).performTextInput("Ann")
            settle(model)
            onNodeWithTag(box).assertTextContains("Ann")
            onNodeWithTag(box).assertTextEquals("Ann")
        }
        model.show(Section.Sync)
        settle(model)
        onNodeWithTag("tool-find").assertIsNotEnabled()
        onNodeWithTag("menu-edit").performClick()
        waitForIdle()
        onNodeWithTag("menu-edit-find").assertIsNotEnabled()
        onNodeWithTag("menu-edit").performClick()
        settle(model)
    }

    private fun frameStyles(block: ComposeUiTest.(Skin) -> Unit) {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = F_WINDOW) { block(skin) }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    private fun ComposeUiTest.menuApp(skin: Skin, files: FakeFiles = FakeFiles()): AppModel {
        val model = model()
        setContent {
            CompositionLocalProvider(LocalClipboardManager provides clipboard) {
                HubTheme(skin = skin) { HubApp(model, files) { } }
            }
        }
        settle(model)
        return model
    }

    /** Keys to the window ([open]: the menu expected open, for reading). */
    private fun ComposeUiTest.menuKeys(open: String?, block: androidx.compose.ui.test.KeyInjectionScope.() -> Unit) {
        // The menus aren't focusable: keys always go to the window, whose focus didn't move.
        onNodeWithTag("menu-bar").performKeyInput(block)
        waitForIdle()
    }

    // Task 14.5: Alt+F opens File; Down then Enter runs its second entry; Esc closes.
    @Test
    fun menusWorkFromTheKeyboard() = frameStyles { skin ->
        val files = FakeFiles()
        val model = menuApp(skin, files)
        menuKeys(null) { withKeyDown(Key.AltLeft) { pressKey(Key.F) } }
        onNodeWithTag("menu-file-open").assertIsDisplayed()
        menuKeys("file") { pressKey(Key.DirectionDown) }
        menuKeys("file") { pressKey(Key.Enter) }
        settle(model)
        assertEquals(listOf("save"), files.asked)
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        // Esc closes the menu, then leaves the bar.
        menuKeys(null) { withKeyDown(Key.AltLeft) { pressKey(Key.F) } }
        menuKeys("file") { pressKey(Key.Escape) }
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        menuKeys(null) { pressKey(Key.Escape) }
        // The bar no longer has the keys: Ctrl+4 goes to the window again.
        keys(model, ctrl = true, key = Key.Four)
        assertEquals(Section.Tasks, model.section)
    }

    // Task 14.5: Right moves to the next menu; the pointer switches menus while one is open.
    @Test
    fun arrowsAndThePointerMoveBetweenMenus() = frameStyles { skin ->
        menuApp(skin)
        menuKeys(null) { withKeyDown(Key.AltLeft) { pressKey(Key.F) } }
        menuKeys("file") { pressKey(Key.DirectionRight) }
        onNodeWithTag("menu-edit-open").assertIsDisplayed()
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        menuKeys("edit") { pressKey(Key.DirectionLeft) }
        onNodeWithTag("menu-file-open").assertIsDisplayed()
        menuKeys("file") { pressKey(Key.Escape) }
        menuKeys(null) { pressKey(Key.Escape) }
        // The pointer.
        onNodeWithTag("menu-file").performClick()
        waitForIdle()
        onNodeWithTag("menu-view").performMouseInput { moveTo(center) }
        waitForIdle()
        onNodeWithTag("menu-view-open").assertIsDisplayed()
        onNodeWithTag("menu-file-open").assertDoesNotExist()
    }

    // Task 14.5: F10, or Alt on its own, gives the bar the keyboard; Enter opens the first menu.
    @Test
    fun f10OrAltAloneGoesToTheBar() = frameStyles { skin ->
        menuApp(skin)
        menuKeys(null) { pressKey(Key.F10) }
        menuKeys(null) { pressKey(Key.Enter) }
        onNodeWithTag("menu-file-open").assertIsDisplayed()
        menuKeys("file") { pressKey(Key.Escape) }
        menuKeys(null) { pressKey(Key.Escape) }
        menuKeys(null) { pressKey(Key.AltLeft) }
        menuKeys(null) { pressKey(Key.DirectionRight) }
        menuKeys(null) { pressKey(Key.DirectionDown) }
        onNodeWithTag("menu-edit-open").assertIsDisplayed()
        // An access key alone, with the bar active.
        menuKeys("edit") { pressKey(Key.Escape) }
        menuKeys(null) { pressKey(Key.V) }
        onNodeWithTag("menu-view-open").assertIsDisplayed()
    }

    // Task 15.2: in an item window the title has the focus, the menus never take Alt, F10 or
    // Escape, Ctrl+Enter saves, and once it closes the frame's keys work again.
    @Test
    fun itemWindowKeysDontReachTheMenus() = frameStyles { skin ->
        val model = menuApp(skin)
        val gravel = store.itemsWithRole(Role.TASK).first { store.item(it)!!.title == "Order gravel" }
        model.openItem(gravel)
        settle(model)
        onNode(androidx.compose.ui.test.isFocused()).assert(hasTestTag("task-title"))
        onNodeWithTag("task-title").performKeyInput { pressKey(Key.AltLeft) }
        onNodeWithTag("task-title").performKeyInput { pressKey(Key.F) }
        onNodeWithTag("task-title").performKeyInput { pressKey(Key.F10) }
        onNodeWithTag("task-title").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        assertNotNull(model.itemWindow)
        onNodeWithTag("task-title").performTextReplacement("Order sand")
        onNodeWithTag("task-title").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Enter) } }
        settle(model)
        assertNull(model.itemWindow)
        assertEquals("Order sand", store.item(gravel)!!.title)
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        // The frame's keys again.
        keys(model, ctrl = true, key = Key.Two)
        assertEquals(Section.Calendar, model.section)
        menuKeys(null) { withKeyDown(Key.AltLeft) { pressKey(Key.F) } }
        onNodeWithTag("menu-file-open").assertIsDisplayed()
    }

    // Review of 15.2: after Esc closes an item window, the arrows still move in the list that opened it.
    @Test
    fun arrowsWorkAfterAnItemWindowCloses() = frameStyles { skin ->
        val model = menuApp(skin)
        open(model, Section.Tasks, "Order gravel")
        val first = model.selected!!.id
        keys(model, key = Key.Enter)
        assertNotNull(model.itemWindow)
        onNode(androidx.compose.ui.test.isFocused()).performKeyInput { pressKey(Key.Escape) }
        settle(model)
        assertNull(model.itemWindow)
        onNode(androidx.compose.ui.test.isFocused()).performKeyInput { pressKey(Key.DirectionDown) }
        settle(model)
        assertNotEquals(first, model.selected?.id)
        // From the Agenda: Enter on a picked task opens it in Tasks; after Esc the Tasks table has the keys.
        onNodeWithTag("section-Agenda").performClick()
        settle(model)
        val tasks = store.itemsWithRole(Role.TASK).mapNotNull { store.item(it)?.title }.toSet()
        val tag = androidx.compose.ui.semantics.SemanticsProperties.TestTag
        val row = onAllNodes(androidx.compose.ui.test.SemanticsMatcher("an Agenda row") { tag in it.config && it.config[tag].startsWith("agenda-row-") })
            .fetchSemanticsNodes().map { it.config[tag] }
            .first { t -> tasks.any { t.endsWith("-$it") } }
        onNodeWithTag(row).performClick()
        settle(model)
        onNodeWithTag("agenda").performKeyInput { pressKey(Key.Enter) }
        settle(model)
        assertEquals(Section.Tasks, model.section)
        assertNotNull(model.itemWindow)
        val opened = model.selected!!.id
        onNode(androidx.compose.ui.test.isFocused()).performKeyInput { pressKey(Key.Escape) }
        settle(model)
        assertNull(model.itemWindow)
        onNode(androidx.compose.ui.test.isFocused()).assert(hasTestTag("tasks"))
        // Down, or Up at the last row: the table moves either way.
        onNode(androidx.compose.ui.test.isFocused()).performKeyInput { pressKey(Key.DirectionDown) }
        settle(model)
        if (model.selected?.id == opened) {
            onNode(androidx.compose.ui.test.isFocused()).performKeyInput { pressKey(Key.DirectionUp) }
            settle(model)
        }
        assertNotEquals(opened, model.selected?.id)
    }

    // Task 14.5: typing is untouched; Ctrl+Alt (AltGr) and Alt+arrows never reach the menus.
    @Test
    fun textBoxesKeepAltKeys() = frameStyles { skin ->
        val model = menuApp(skin)
        open(model, Section.Notes, "Fence posts")
        onNodeWithTag("title").requestFocus()
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.CtrlLeft) { withKeyDown(Key.AltRight) { pressKey(Key.E) } } }
        waitForIdle()
        onNodeWithTag("menu-edit-open").assertDoesNotExist()
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.AltLeft) { pressKey(Key.DirectionRight) } }
        waitForIdle()
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        onNodeWithTag("title").performTextInput("!")
        settle(model)
        onNodeWithTag("title").assertTextContains("!", substring = true)
    }

    // Review of 14.5: menu mode ends on any press outside the bar; Alt held through a click isn't Alt alone.
    @Test
    fun aClickEndsMenuModeAndCancelsAlt() = frameStyles { skin ->
        val model = menuApp(skin)
        // Alt alone, then a click in a text field: typing reaches the field.
        open(model, Section.Notes, "Fence posts")
        menuKeys(null) { pressKey(Key.AltLeft) }
        onNodeWithTag("title").performClick()
        waitForIdle()
        onNodeWithTag("title").performTextInput("Q")
        settle(model)
        onNodeWithTag("title").assertTextContains("Q", substring = true)
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        // F10, then a click elsewhere: the access letter goes to the field, not the menus.
        menuKeys(null) { pressKey(Key.F10) }
        onNodeWithTag("title").performClick()
        waitForIdle()
        onNodeWithTag("title").performKeyInput { pressKey(Key.V) }
        waitForIdle()
        onNodeWithTag("menu-view-open").assertDoesNotExist()
        // Alt down, a click, Alt up: the bar stays inactive, so Ctrl+4 still switches apps.
        onNodeWithTag("title").performKeyInput { keyDown(Key.AltLeft) }
        onNodeWithTag("title").performClick()
        onNodeWithTag("title").performKeyInput { keyUp(Key.AltLeft) }
        waitForIdle()
        keys(model, ctrl = true, key = Key.Four)
        assertEquals(Section.Tasks, model.section)
        // A menu opened, then a click outside: it closes.
        onNodeWithTag("menu-file").performClick()
        waitForIdle()
        onNodeWithTag("section-Notes").performClick()
        settle(model)
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        assertEquals(Section.Notes, model.section)
    }

    // Review of 14.5: Alt held while the window loses the focus (Alt+Tab) doesn't turn menu mode on.
    @Test
    fun losingTheWindowForgetsAlt() = frameStyles { skin ->
        val model = model()
        val window = object : WindowInfo {
            var focused by mutableStateOf(true)
            override val isWindowFocused: Boolean get() = focused
        }
        setContent {
            CompositionLocalProvider(LocalWindowInfo provides window) { HubTheme(skin = skin) { HubApp(model) { } } }
        }
        settle(model)
        menuKeys(null) { keyDown(Key.AltLeft) }
        window.focused = false
        waitForIdle()
        window.focused = true
        waitForIdle()
        menuKeys(null) { keyUp(Key.AltLeft) }
        keys(model, ctrl = true, key = Key.Four)
        assertEquals(Section.Tasks, model.section)
        // With the bar active, losing the window closes it too.
        menuKeys(null) { pressKey(Key.F10) }
        window.focused = false
        waitForIdle()
        window.focused = true
        waitForIdle()
        keys(model, ctrl = true, key = Key.Five)
        assertEquals(Section.Notes, model.section)
    }

    // Review of 14.5: a slow press on an open menu's title closes it (no timing involved).
    @Test
    fun aSlowPressOnTheOpenTitleClosesIt() = frameStyles { skin ->
        menuApp(skin)
        onNodeWithTag("menu-file").performClick()
        waitForIdle()
        onNodeWithTag("menu-file-open").assertIsDisplayed()
        onNodeWithTag("menu-file").performMouseInput {
            press()
            advanceEventTime(1500)
            release()
        }
        waitForIdle()
        onNodeWithTag("menu-file-open").assertDoesNotExist()
    }

    // A press on the bar's empty part, right of the titles, closes the menu like any press outside it.
    @Test
    fun aPressOnTheEmptyBarClosesTheMenu() = frameStyles { skin ->
        menuApp(skin)
        onNodeWithTag("menu-file").performClick()
        waitForIdle()
        onNodeWithTag("menu-file-open").assertIsDisplayed()
        onNodeWithTag("menu-bar").performMouseInput { click(centerRight - Offset(4f, 0f)) }
        waitForIdle()
        onNodeWithTag("menu-file-open").assertDoesNotExist()
        // A title still opens it.
        onNodeWithTag("menu-file").performClick()
        waitForIdle()
        onNodeWithTag("menu-file-open").assertIsDisplayed()
    }
}
