package org.crosspda.hub.desktop

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.focusable
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsFocused
import androidx.compose.ui.test.assertIsNotFocused
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.isFocused
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.requestFocus
import androidx.compose.ui.test.withKeyDown
import org.crosspda.hub.desktop.ui.components.DialogTabs
import org.crosspda.hub.desktop.ui.components.dialogKey
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.graphics.toPixelMap
import org.crosspda.hub.desktop.ui.components.TextBox
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.getBoundsInRoot
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onLast
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.DpRect
import androidx.compose.ui.unit.width
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.EventDraft
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.ui.components.EditWindow
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.dialogBodyLimit
import org.crosspda.hub.desktop.ui.components.dialogWidth
import org.crosspda.hub.desktop.ui.components.messageFill
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.HubTheme
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/** The item dialog's card (design D18, task 15.1). */
@OptIn(ExperimentalTestApi::class)
class DialogTest {
    /** [block] in a [w] x [h] dp window, in the Classic and the Native style (or only [skins]). */
    private fun inWindow(w: Float, h: Float, skins: List<Skin> = listOf(LightSkin, NativeLightSkin), block: ComposeUiTest.(Skin) -> Unit) {
        for (skin in skins) {
            try {
                runSkikoComposeUiTest(size = Size(w, h), density = Density(1f)) { block(skin) }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    private fun ComposeUiTest.window(skin: Skin, dirty: () -> Boolean = { false }, onOk: () -> Unit = {}, onCancel: () -> Unit = {}, content: @androidx.compose.runtime.Composable () -> Unit) {
        setContent {
            HubTheme(skin = skin) {
                EditWindow("Task", dirty(), "win", onOk = onOk, onCancel = onCancel, footerStart = { ActionLink("Move to Trash", "win-trash", {}) }) { content() }
            }
        }
    }

    private fun DpRect.inside(w: Float, h: Float) = left.value >= 0f && top.value >= 0f && right.value <= w + 0.5f && bottom.value <= h + 0.5f

    @Test
    fun theCardIs640WideAndCentred() = inWindow(1280f, 800f) { skin ->
        window(skin) { Label("fields") }
        val card = onNodeWithTag("win").getBoundsInRoot()
        assertEquals(640f, card.width.value, 0.5f)
        assertEquals(320f, card.left.value, 0.5f)
        assertEquals(800f - card.bottom.value, card.top.value, 0.5f)
        onNodeWithTag("win-ok").assertTextEquals("Save")
        // Footer: Move to Trash on the left, Cancel then Save on the right, each at least 96 dp.
        val trash = onNodeWithTag("win-trash").getBoundsInRoot()
        val cancel = onNodeWithTag("win-cancel").getBoundsInRoot()
        val save = onNodeWithTag("win-ok").getBoundsInRoot()
        assertTrue(trash.right < cancel.left && cancel.right < save.left)
        assertTrue(cancel.width.value >= 96f && save.width.value >= 96f)
    }

    @Test
    fun aNarrowWindowGivesTheCardItsWidthLess48() = inWindow(600f, 400f, listOf(LightSkin)) { skin ->
        window(skin) { Label("fields") }
        assertEquals(552f, onNodeWithTag("win").getBoundsInRoot().width.value, 0.5f)
        assertTrue(onNodeWithTag("win-title").getBoundsInRoot().inside(600f, 400f))
        assertTrue(onNodeWithTag("win-ok").getBoundsInRoot().inside(600f, 400f))
    }

    @Test
    fun longContentScrollsTheBodyAndSaveStays() = inWindow(1280f, 800f) { skin ->
        window(skin) {
            Box(Modifier.width(100.dp).height(2000.dp))
            Label("the end", tag = "end")
        }
        val card = onNodeWithTag("win").getBoundsInRoot()
        val margin = if (skin.style == org.crosspda.hub.desktop.ui.skin.SkinStyle.Fluent) 48f else 24f
        assertEquals(margin, card.top.value, 0.5f)
        assertEquals(800f - margin, card.bottom.value, 0.5f)
        onNodeWithTag("win-ok").assertIsDisplayed()
        assertTrue(onNodeWithTag("win-ok").getBoundsInRoot().inside(1280f, 800f))
        onNodeWithTag("end").performScrollTo()
        onNodeWithTag("end").assertIsDisplayed()
        onNodeWithTag("win-title").assertIsDisplayed()
        onNodeWithTag("win-ok").assertIsDisplayed()
    }

    @Test
    fun aLowWindowDropsTheMarginsAndKeepsHeaderAndFooter() = inWindow(600f, 220f, listOf(LightSkin)) { skin ->
        window(skin) { Box(Modifier.width(100.dp).height(2000.dp)) }
        val card = onNodeWithTag("win").getBoundsInRoot()
        assertEquals(0f, card.top.value, 0.5f)
        assertEquals(220f, card.bottom.value, 0.5f)
        assertTrue(onNodeWithTag("win-title").getBoundsInRoot().inside(600f, 220f))
        assertTrue(onNodeWithTag("win-ok").getBoundsInRoot().inside(600f, 220f))
    }

    @Test
    fun escapeClosesOrAsks() = inWindow(1280f, 800f) { skin ->
        var dirty by mutableStateOf(false)
        var cancelled = 0
        window(skin, dirty = { dirty }, onCancel = { cancelled++ }) { Label("fields") }
        onNodeWithTag("modal-focus").performKeyInput { pressKey(Key.Escape) }
        assertEquals(1, cancelled)
        dirty = true
        waitForIdle()
        onNodeWithTag("modal-focus").performKeyInput { pressKey(Key.Escape) }
        onNodeWithTag("win-ask").assertIsDisplayed()
        assertEquals(400f, onNodeWithTag("win-ask").getBoundsInRoot().width.value, 0.5f)
        // Escape in the question keeps editing.
        onAllNodesWithTag("modal-focus").onLast().performKeyInput { pressKey(Key.Escape) }
        onNodeWithTag("win-ask").assertDoesNotExist()
        onNodeWithTag("win-title").assertIsDisplayed()
        assertEquals(1, cancelled)
    }

    @Test
    fun aMessageBarShowsItsTextAndButtons() = inWindow(1280f, 800f) { skin ->
        var kept = 0
        setContent {
            HubTheme(skin = skin) {
                EditWindow("Task", false, "win", onOk = {}, onCancel = {}, message = {
                    MessageBar("Save your changes first?", "ask", MessageKind.Question) { ActionLink("Keep editing", "ask-keep", { kept++ }) }
                    MessageBar("Type the due date as YYYY-MM-DD", "problem", MessageKind.Problem)
                }) { Label("fields", tag = "fields") }
            }
        }
        onNodeWithTag("ask").assertTextEquals("Save your changes first?")
        onNodeWithTag("problem").assertTextEquals("Type the due date as YYYY-MM-DD")
        onNodeWithTag("ask-keep").performClick()
        assertEquals(1, kept)
        // The bars sit between the header and the body.
        val bar = onNodeWithTag("ask-bar").getBoundsInRoot()
        assertTrue(onNodeWithTag("win-title").getBoundsInRoot().bottom <= bar.top)
        assertTrue(onNodeWithTag("problem-bar").getBoundsInRoot().bottom <= onNodeWithTag("fields").getBoundsInRoot().top)
    }

    @Test
    fun widthAndHeightRules() {
        assertEquals(640f, dialogWidth(640.dp, 1280.dp).value)
        assertEquals(640f, dialogWidth(640.dp, 688.dp).value)
        assertEquals(552f, dialogWidth(640.dp, 600.dp).value)
        assertEquals(360f, dialogWidth(640.dp, 300.dp).value)
        assertEquals(400f, dialogWidth(400.dp, 1280.dp).value)
        // 800 high, 48 margins, 200 fixed: 504 of body.
        assertEquals(504, dialogBodyLimit(800, 48, 200, 120))
        // Under 120 with the margins: the whole height less the fixed parts.
        assertEquals(60, dialogBodyLimit(260, 24, 200, 120))
        assertEquals(0, dialogBodyLimit(100, 24, 200, 120))
    }

    @Test
    fun theNewTextHasEnoughContrast() {
        fun lum(c: androidx.compose.ui.graphics.Color): Double {
            fun ch(v: Float) = if (v <= 0.03928f) v / 12.92 else Math.pow((v + 0.055) / 1.055, 2.4)
            return 0.2126 * ch(c.red) + 0.7152 * ch(c.green) + 0.0722 * ch(c.blue)
        }
        fun ratio(a: androidx.compose.ui.graphics.Color, b: androidx.compose.ui.graphics.Color): Double {
            val (x, y) = lum(a) to lum(b)
            return (maxOf(x, y) + 0.05) / (minOf(x, y) + 0.05)
        }
        for (skin in listOf(LightSkin, org.crosspda.hub.desktop.ui.skin.DarkSkin, NativeLightSkin, org.crosspda.hub.desktop.ui.skin.NativeDarkSkin)) {
            val c = skin.colors
            val pairs = mapOf(
                "message text" to ratio(c.text, messageFill(MessageKind.Question, c)),
                "problem text" to ratio(c.text, messageFill(MessageKind.Problem, c)),
                "type line and close mark" to ratio(c.secondary, c.background),
                "title" to ratio(c.text, c.background),
            )
            for ((what, r) in pairs) assertTrue(r >= 4.5, "${skin.name}: $what is $r:1")
        }
    }

    @Test
    fun theFooterKeepsCancelAndSaveInANarrowWindow() = inWindow(450f, 600f, listOf(LightSkin)) { skin ->
        val draft = EventDraft(
            title = "Bins", body = "", allDay = false, date = "2027-01-12", endDate = "2027-01-12", start = "07:00", end = "07:30",
            location = "", repeat = RepeatChoice.Weekly, weekdays = 0, alarms = emptyList(), isPrivate = false, tags = emptyList(),
        )
        setContent {
            HubTheme(skin = skin) {
                org.crosspda.hub.desktop.ui.panels.EventWindow(
                    draft, 20270112, "Every week", "Europe/London", 20270105, emptyList(), emptyList(), emptyList(), emptyList(),
                    editable = true, saving = false, saveProblem = null, onSearch = { _, _ -> }, onSave = { _, _, _, _ -> },
                    onCancel = {}, onOpen = {}, onNew = {}, onDeleteDate = {}, onDeleteAll = {},
                )
            }
        }
        for (t in listOf("event-window-ok", "event-window-cancel", "delete-only", "delete-all")) {
            onNodeWithTag(t).assertIsDisplayed()
            val b = onNodeWithTag(t).getBoundsInRoot()
            assertTrue(b.width.value >= 40f && b.inside(450f, 600f), "$t at $b")
        }
        // Save stays last, at the footer's right.
        assertTrue(onNodeWithTag("event-window-cancel").getBoundsInRoot().right < onNodeWithTag("event-window-ok").getBoundsInRoot().left)
    }

    // Task 15.2: keyboard and focus.
    private fun ComposeUiTest.keyWindow(
        skin: Skin, onOk: () -> Unit = {}, onCancel: () -> Unit = {}, tabs: Boolean = false, dirty: () -> Boolean = { false },
        body: @androidx.compose.runtime.Composable () -> Unit = {},
    ): () -> String {
        var title by mutableStateOf("Fix fence")
        var page by mutableStateOf(0)
        setContent {
            HubTheme(skin = skin) {
                val focus = androidx.compose.runtime.remember { androidx.compose.ui.focus.FocusRequester() }
                EditWindow(
                    "Task", dirty(), "win", onOk = onOk, onCancel = onCancel, initialFocus = focus,
                    tabs = if (tabs) DialogTabs(listOf("Task", "Note", "Links"), page, "pages") { page = it } else null,
                    footerStart = { ActionLink("Move to Trash", "win-trash", {}) },
                ) {
                    TextBox(title, { title = it }, "title", focusRequester = focus)
                    Label("page $page", tag = "page")
                    body()
                }
            }
        }
        waitForIdle()
        return { title }
    }

    @Test
    fun theTitleHasTheFocusFirst() = inWindow(1280f, 800f) { skin ->
        val title = keyWindow(skin)
        onNode(isFocused()).assert(hasTestTag("title"))
        onNodeWithTag("title").performTextInput("!")
        assertEquals("Fix fence!", title())
    }

    @Test
    fun tabPastTheLastButtonGoesBackToTheTitle() = inWindow(1280f, 800f) { skin ->
        keyWindow(skin)
        onNodeWithTag("win-ok").requestFocus()
        onNodeWithTag("win-ok").performKeyInput { pressKey(Key.Tab) }
        waitForIdle()
        onNode(isFocused()).assert(hasTestTag("title"))
        // The close mark is not a stop: Shift+Tab from the title stays in the dialog, not on it.
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.ShiftLeft) { pressKey(Key.Tab) } }
        waitForIdle()
        onNodeWithTag("win-close").assertIsNotFocused()
        onNode(isFocused()).assert(hasAnyAncestor(hasTestTag("win")))
    }

    @Test
    fun ctrlEnterSavesFromAMultiLineBoxAndEnterInTheTitleDoesNot() = inWindow(1280f, 800f) { skin ->
        var saved = 0
        var note by mutableStateOf("Posts")
        keyWindow(skin, onOk = { saved++ }) { TextBox(note, { note = it }, "note", lines = 4) }
        onNodeWithTag("title").performKeyInput { pressKey(Key.Enter) }
        waitForIdle()
        assertEquals(0, saved)
        onNodeWithTag("note").requestFocus()
        onNodeWithTag("note").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Enter) } }
        waitForIdle()
        assertEquals(1, saved)
        assertEquals("Posts", note)
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Enter) } }
        waitForIdle()
        assertEquals(2, saved)
    }

    @Test
    fun ctrlTabAndTheArrowsChangeTab() = inWindow(1280f, 800f) { skin ->
        keyWindow(skin, tabs = true)
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.CtrlLeft) { pressKey(Key.Tab) } }
        waitForIdle()
        onNodeWithTag("page").assertTextEquals("page 1")
        onNode(isFocused()).assert(hasTestTag("title"))
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.CtrlLeft) { withKeyDown(Key.ShiftLeft) { pressKey(Key.Tab) } } }
        onNodeWithTag("title").performKeyInput { withKeyDown(Key.CtrlLeft) { withKeyDown(Key.ShiftLeft) { pressKey(Key.Tab) } } }
        waitForIdle()
        onNodeWithTag("page").assertTextEquals("page 2")
        // The tabs are one stop: Left and Right on it change tab.
        onNodeWithTag("pages").requestFocus()
        onNodeWithTag("pages").performKeyInput { pressKey(Key.DirectionLeft) }
        waitForIdle()
        onNodeWithTag("page").assertTextEquals("page 1")
        onNodeWithTag("pages").performKeyInput { pressKey(Key.DirectionRight); pressKey(Key.DirectionRight); pressKey(Key.DirectionRight) }
        waitForIdle()
        onNodeWithTag("page").assertTextEquals("page 2")
        onNodeWithTag("pages-0").assertIsNotFocused()
        onNodeWithTag("pages").performKeyInput { pressKey(Key.Tab) }
        waitForIdle()
        onNode(isFocused()).assert(hasAnyAncestor(hasTestTag("pages")).not() and hasTestTag("pages").not())
    }

    @Test
    fun escapeClosesAnOpenPopupFirst() = inWindow(1280f, 800f) { skin ->
        var cancelled = 0
        var open by mutableStateOf(false)
        keyWindow(skin, onCancel = { cancelled++ }) {
            ActionLink("Repeat", "repeat", { open = true })
            if (open) {
                androidx.compose.ui.window.Popup(
                    onDismissRequest = { open = false },
                    properties = androidx.compose.ui.window.PopupProperties(focusable = true),
                ) {
                    val f = androidx.compose.runtime.remember { androidx.compose.ui.focus.FocusRequester() }
                    androidx.compose.runtime.LaunchedEffect(Unit) { f.requestFocus() }
                    // As a dropdown's list: it has the focus and closes on Escape itself.
                    Box(
                        Modifier.width(100.dp).height(60.dp).focusRequester(f)
                            .onPreviewKeyEvent { e -> (e.key == Key.Escape).also { if (it && e.type == KeyEventType.KeyDown) open = false } }
                            .focusable().testTag("list"),
                    )
                }
            }
        }
        onNodeWithTag("repeat").performClick()
        waitForIdle()
        onNodeWithTag("list").assertIsFocused()
        onNodeWithTag("list").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        onNodeWithTag("list").assertDoesNotExist()
        onNodeWithTag("win").assertIsDisplayed()
        assertEquals(0, cancelled)
        onNodeWithTag("title").requestFocus()
        onNodeWithTag("title").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        assertEquals(1, cancelled)
    }

    // Review of 15.2: the question keeps the focus while open; Keep editing gives it back to the title.
    @Test
    fun theQuestionKeepsTheFocus() = inWindow(1280f, 800f) { skin ->
        val title = keyWindow(skin, dirty = { true })
        onNodeWithTag("title").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        onNodeWithTag("win-ask").assertIsDisplayed()
        onNodeWithTag("title").assertIsNotFocused()
        onNode(isFocused()).assert(hasAnyAncestor(hasTestTag("win")).not())
        onNode(isFocused()).performKeyInput { pressKey(Key.A) }
        waitForIdle()
        assertEquals("Fix fence", title())
        onNodeWithTag("win-ask-keep").performClick()
        waitForIdle()
        onNodeWithTag("win-ask").assertDoesNotExist()
        onNodeWithTag("title").assertIsFocused()
    }

    @OptIn(androidx.compose.ui.InternalComposeUiApi::class)
    @Test
    fun ctrlEnterHeldDownSavesOnce() {
        var saved = 0
        val state = org.crosspda.hub.desktop.ui.components.DialogKeyState()
        fun send(type: KeyEventType, ctrl: Boolean = true) =
            dialogKey(androidx.compose.ui.input.key.KeyEvent(Key.Enter, type, isCtrlPressed = ctrl), state, onSave = { saved++ })
        assertTrue(send(KeyEventType.KeyDown))
        assertTrue(send(KeyEventType.KeyDown))
        assertTrue(send(KeyEventType.KeyDown))
        assertEquals(1, saved)
        // Ctrl let go first, then Enter: the next press saves again.
        send(KeyEventType.KeyUp, ctrl = false)
        send(KeyEventType.KeyDown)
        assertEquals(2, saved)
        send(KeyEventType.KeyUp)
        send(KeyEventType.KeyDown)
        assertEquals(3, saved)
    }

    @Test
    fun theFocusedTabRowMarksTheSelectedTab() = inWindow(1280f, 800f) { skin ->
        keyWindow(skin, tabs = true)
        val before = onNodeWithTag("pages-0").captureToImage().toPixelMap().let { m -> (0 until m.width).flatMap { x -> (0 until m.height).map { y -> m[x, y] } } }
        onNodeWithTag("pages").requestFocus()
        waitForIdle()
        val after = onNodeWithTag("pages-0").captureToImage().toPixelMap().let { m -> (0 until m.width).flatMap { x -> (0 until m.height).map { y -> m[x, y] } } }
        assertTrue(before != after, "no focus mark")
    }
}
