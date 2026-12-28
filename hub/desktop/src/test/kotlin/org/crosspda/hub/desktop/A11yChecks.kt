package org.crosspda.hub.desktop

import androidx.compose.ui.input.key.Key
import androidx.compose.ui.semantics.SemanticsActions
import androidx.compose.ui.semantics.SemanticsNode
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.semantics.getOrNull
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.isFocused
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.pressKey

// Shared checks for the accessibility tests (redesign 15.11).

/** What [controlProblems] found: how many controls it visited and what each one lacks. */
class ControlCheck(val visited: Int, val problems: List<String>)

/**
 * Every control under [root] (something that can be clicked, typed in,
 * ticked or focused): those with no role (one-stop groups excepted: they
 * are named, their items carry the roles; text boxes are known by their
 * text) or no name, as "tag: what is missing".
 */
@OptIn(ExperimentalTestApi::class)
fun ComposeUiTest.controlProblems(root: String): ControlCheck {
    val out = mutableListOf<String>()
    var visited = 0
    fun walk(n: SemanticsNode) {
        val cfg = n.config
        val click = SemanticsActions.OnClick in cfg
        val typed = SemanticsActions.SetText in cfg
        val toggled = SemanticsProperties.ToggleableState in cfg
        val focusable = SemanticsProperties.Focused in cfg
        if (click || typed || toggled || focusable) {
            visited++
            val tag = cfg.getOrNull(SemanticsProperties.TestTag) ?: "#${n.id}"
            val role = cfg.getOrNull(SemanticsProperties.Role)
            val name = listOfNotNull(
                cfg.getOrNull(SemanticsProperties.ContentDescription)?.joinToString(),
                cfg.getOrNull(SemanticsProperties.Text)?.joinToString { it.text },
                if (typed) cfg.getOrNull(SemanticsProperties.EditableText)?.text else null,
            ).joinToString().trim()
            val group = SemanticsProperties.SelectableGroup in cfg
            if (role == null && !typed && !group) out += "$tag: no role"
            if (name.isEmpty()) out += "$tag: no name"
        }
        for (k in n.children) walk(k)
    }
    walk(onNodeWithTag(root).fetchSemanticsNode())
    return ControlCheck(visited, out)
}

/** The test tag of the node with the keyboard focus (or of the nearest tagged node holding it). */
@OptIn(ExperimentalTestApi::class)
fun ComposeUiTest.focusedTag(): String? {
    var n: SemanticsNode? = onAllNodes(isFocused(), useUnmergedTree = true).fetchSemanticsNodes().firstOrNull()
    while (n != null) {
        n.config.getOrNull(SemanticsProperties.TestTag)?.let { return it }
        n = n.parent
    }
    return null
}

/** Tab, once. */
@OptIn(ExperimentalTestApi::class)
fun ComposeUiTest.tab() {
    onRoot().performKeyInput { pressKey(Key.Tab) }
    waitForIdle()
}

/** Tab until [tag] has the focus, at most [limit] times (a failure, not a hang, if it never does). */
@OptIn(ExperimentalTestApi::class)
fun ComposeUiTest.tabTo(tag: String, limit: Int = 40) {
    var n = 0
    while (focusedTag() != tag) {
        check(n++ < limit) { "Tab never reached $tag (at ${focusedTag()})" }
        tab()
    }
}
