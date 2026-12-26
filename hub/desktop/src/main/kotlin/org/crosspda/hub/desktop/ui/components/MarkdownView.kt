package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.platform.UriHandler
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.LinkAnnotation
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.TextLinkStyles
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.withLink
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// A note body rendered (the Notes View, design D9): the device's Markdown
// (NoteMarkdown.kt) with bold, italic and underline, headings, bullet and
// numbered lists, checkboxes and links. Attachments and images live on the
// device's card, so they show as their names only. Web links go to [onLink]
// (the app opens them in the browser). Anything else is shown as written.

/** Each block's text is tagged "[tag]-<line>", a checkbox "[tag]-check-<line>". */
@Composable
fun MarkdownView(
    body: String,
    tag: String,
    /** A checkbox clicked: its mark's offset in [body]; null: read only. */
    onToggle: ((Int) -> Unit)?,
    onDoubleClick: () -> Unit = {},
    /** A web link clicked: its target as written (the caller checks it before opening anything). */
    onLink: (String) -> Unit = {},
    modifier: Modifier = Modifier,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val blocks = remember(body) { parseMarkdown(body) }
    val step = skin.metrics.lDp + skin.metrics.mDp
    val guard = remember { ClickGuard() }
    val link by rememberUpdatedState(onLink)
    val double by rememberUpdatedState(onDoubleClick)
    val handler = remember {
        object : UriHandler {
            override fun openUri(uri: String) {
                if (guard.link(uri)) link(uri)
            }
        }
    }
    CompositionLocalProvider(LocalUriHandler provides handler) {
    Column(
        // A double click on text goes to Edit; not one that clicked a link or a checkbox.
        modifier.pointerInput(Unit) { detectTapGestures(onDoubleTap = { if (guard.quiet()) double() }) }.testTag(tag),
        verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp),
    ) {
        for ((i, b) in blocks.withIndex()) {
            if (b.lineStart == b.lineEnd) {
                Spacer(Modifier.height(skin.metrics.mDp))
                continue
            }
            val role = when {
                b.kind != BlockKind.Heading -> TextRole.Editor
                b.level == 1 -> TextRole.Title
                b.level == 2 -> TextRole.Heading
                else -> TextRole.Body
            }
            val done = b.kind == BlockKind.Checkbox && b.checked
            val text = remember(body, i, c.link, c.faint) { inlineText(body, b, c.link, c.faint, done) }
            val style = skin.style(role, if (b.kind == BlockKind.Code) c.secondary else c.text, bold = b.kind == BlockKind.Heading)
                .let { if (b.kind == BlockKind.Code) it.copy(fontFamily = FontFamily.Monospace) else it }
            Row(Modifier.fillMaxWidth().padding(start = step * b.level), verticalAlignment = Alignment.Top) {
                when (b.kind) {
                    BlockKind.Bullet -> Marker("\u2022")
                    BlockKind.Numbered -> Marker("${b.number}.")
                    BlockKind.Checkbox -> Box(Modifier.width(step + skin.metrics.mDp).padding(top = skin.metrics.xsDp)) {
                        CheckBox(b.checked, "$tag-check-$i") {
                            guard.touched()
                            if (onToggle != null) onToggle(b.checkOffset)
                        }
                    }
                    else -> {}
                }
                BasicText(text, Modifier.weight(1f).testTag("$tag-$i"), style = style)
            }
        }
    }
    }
}

/**
 * Keeps a double click on a link or a checkbox from doing more: the same
 * link isn't opened twice, and the text's double click (to Edit) is ignored
 * just after a link or checkbox took a click.
 */
private class ClickGuard {
    private var lastUri = ""
    private var lastAt = 0L

    private fun now() = System.nanoTime() / 1_000_000

    /** True if [uri] should open: not the one just opened. */
    fun link(uri: String): Boolean {
        val t = now()
        val again = uri == lastUri && t - lastAt < DOUBLE_CLICK_MS
        lastUri = uri
        lastAt = t
        return !again
    }

    fun touched() {
        lastUri = ""
        lastAt = now()
    }

    /** No link or checkbox took a click just now. */
    fun quiet(): Boolean = now() - lastAt >= DOUBLE_CLICK_MS
}

@Composable
private fun Marker(text: String) {
    val skin = LocalSkin.current
    Box(Modifier.width(skin.metrics.lDp + skin.metrics.mDp + skin.metrics.mDp)) { Label(text, TextRole.Editor, skin.colors.secondary) }
}

/** A block's runs as styled text: markers hidden, links by name. A ticked item is struck through and faint. */
fun inlineText(body: String, b: MdBlock, link: Color, faint: Color, done: Boolean): AnnotatedString = AnnotatedString.Builder().apply {
    val start = length
    val links = webLinks(body, b)
    for (run in b.runs) {
        val style = SpanStyle(
            fontWeight = if (run.style and STYLE_BOLD != 0) FontWeight.Bold else null,
            fontStyle = if (run.style and STYLE_ITALIC != 0) FontStyle.Italic else null,
            textDecoration = if (run.style and STYLE_UNDERLINE != 0) TextDecoration.Underline else null,
        )
        pushStyle(style)
        when (run.kind) {
            // A web link shows its name; its brackets and URL are left out.
            RunKind.Text -> {
                var at = run.start
                while (at < run.end) {
                    val l = links.firstOrNull { at >= it.start && at < it.end }
                    at = when {
                        l == null -> {
                            val stop = minOf(links.filter { it.start > at }.minOfOrNull { it.start } ?: run.end, run.end)
                            append(body, at, stop)
                            stop
                        }
                        at >= l.nameStart && at < l.nameEnd -> {
                            val stop = minOf(l.nameEnd, run.end)
                            withLink(LinkAnnotation.Url(l.target, TextLinkStyles(SpanStyle(color = link, textDecoration = TextDecoration.Underline)))) {
                                append(body.substring(at, stop))
                            }
                            stop
                        }
                        at < l.nameStart -> minOf(l.nameStart, run.end)
                        else -> minOf(l.end, run.end)
                    }
                }
            }
            // Attachments stay on the device's card: the name only, in the link colour.
            RunKind.Attachment, RunKind.Image -> {
                pushStyle(SpanStyle(color = link))
                append(if (run.kind == RunKind.Image) "\uD83D\uDDBC " else "\uD83D\uDCCE ")
                append(body.substring(run.nameStart, run.nameEnd))
                pop()
            }
        }
        pop()
    }
    if (done) addStyle(SpanStyle(color = faint, textDecoration = TextDecoration.LineThrough), start, length)
}.toAnnotatedString()
