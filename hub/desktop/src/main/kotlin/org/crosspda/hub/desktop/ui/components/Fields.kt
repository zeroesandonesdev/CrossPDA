package org.crosspda.hub.desktop.ui.components

import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.withFrameNanos
import androidx.compose.foundation.background
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.runtime.getValue
import androidx.compose.ui.text.TextRange
import androidx.compose.runtime.setValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.input.VisualTransformation
import androidx.compose.ui.unit.Dp
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.runtime.Composable
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics

/**
 * Find (Ctrl+F, the toolbar's Find, Edit > Find..., design D19): each
 * [ask] sends the focus to the shown screen's search box, its text
 * selected. The window holds one and gives it through [LocalFind].
 */
class FindRequest {
    var asked by mutableIntStateOf(0)
        private set

    fun ask() {
        asked++
    }
}

/** The window's [FindRequest]; a screen's search box passes its [FindRequest.asked] as [TextBox]'s `selectAllOn`. */
val LocalFind = compositionLocalOf { FindRequest() }

/**
 * A text box tagged [tag], as wide as [modifier] makes it. One line: Enter
 * calls [onSubmit]. [lines] > 1: several lines, Enter starts a new one, at
 * least [lines] rows high. [problem] draws the border in the today colour.
 * Each time [selectAllOn] changes after the box is shown, it takes the
 * focus with its whole text selected (Find).
 */
@Composable
fun TextBox(
    value: String, onChange: (String) -> Unit, tag: String, modifier: Modifier = Modifier, placeholder: String = "",
    enabled: Boolean = true, lines: Int = 1, problem: Boolean = false, role: TextRole = TextRole.Detail,
    visualTransformation: VisualTransformation = VisualTransformation.None,
    keyboardOptions: KeyboardOptions = KeyboardOptions.Default,
    onSubmit: () -> Unit = {},
    /** Lets a dialog put the focus here (its title box). */
    focusRequester: androidx.compose.ui.focus.FocusRequester? = null,
    /** Several lines filling the height [modifier] gives (a dialog's Note tab): a click anywhere in it types. */
    fillHeight: Boolean = false,
    /** Its name to screen readers; by default its [FieldRow]'s label, else the placeholder. */
    name: String? = null,
    selectAllOn: Int? = null,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    val minHeight = skin.metrics.rowHeightDp * lines
    val requester = focusRequester ?: if (selectAllOn != null) remember { androidx.compose.ui.focus.FocusRequester() } else null
    val spoken = fieldName(name, placeholder)
    FieldFrame(
        modifier, source, problem, multiLine = lines > 1 || fillHeight,
        classic = Modifier.border(1.dp, if (problem) c.today else c.divider).heightIn(min = if (lines > 1) minHeight else 0.dp)
            .padding(horizontal = skin.metrics.sDp + skin.metrics.xsDp, vertical = skin.metrics.xsDp + skin.metrics.xsDp),
        fluentMinHeight = minHeight,
    ) {
        if (value.isEmpty() && placeholder.isNotEmpty()) Label(placeholder, role, c.faint)
        val fieldModifier = Modifier.fillMaxWidth().then(if (fillHeight) Modifier.fillMaxHeight() else Modifier)
            .spokenAs(spoken).testTag(tag).submitOnEnter(lines == 1 && !fillHeight, enabled, onSubmit)
        val textStyle = skin.style(role, if (enabled) c.text else c.faint)
        if (requester == null) {
            BasicTextField(
                value, onChange, singleLine = lines == 1 && !fillHeight, readOnly = !enabled,
                textStyle = textStyle, cursorBrush = SolidColor(c.text),
                visualTransformation = visualTransformation, keyboardOptions = keyboardOptions, interactionSource = source,
                modifier = fieldModifier,
            )
        } else {
            // A box the dialog focuses first: the cursor starts at the end of the text.
            var state by remember { mutableStateOf(TextFieldValue(value, TextRange(value.length))) }
            val shown = if (state.text == value) state else state.copy(text = value)
            if (selectAllOn != null) {
                // Only a change after the box is shown: coming back to a screen doesn't take the focus.
                val seen = remember { intArrayOf(selectAllOn) }
                LaunchedEffect(selectAllOn) {
                    if (selectAllOn == seen[0]) return@LaunchedEffect
                    seen[0] = selectAllOn
                    runCatching { requester.requestFocus() }
                    withFrameNanos { }
                    state = TextFieldValue(value, TextRange(0, value.length))
                }
            }
            BasicTextField(
                shown, { state = it; if (it.text != value) onChange(it.text) }, singleLine = lines == 1 && !fillHeight, readOnly = !enabled,
                textStyle = textStyle, cursorBrush = SolidColor(c.text),
                visualTransformation = visualTransformation, keyboardOptions = keyboardOptions, interactionSource = source,
                modifier = Modifier.focusRequester(requester).then(fieldModifier),
            )
        }
    }
}

/**
 * A dialog's title as a box tagged [tag] (an item's title in its header):
 * the Title text role with no frame, a 2 dp line under it in the accent
 * colour while it has the focus, [placeholder] in the faint colour while
 * empty. Enter does nothing. The cursor starts at the end of the text.
 */
@Composable
fun TitleBox(
    value: String, onChange: (String) -> Unit, tag: String, placeholder: String = "Title", enabled: Boolean = true,
    focusRequester: androidx.compose.ui.focus.FocusRequester? = null,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    val focused by source.collectIsFocusedAsState()
    var state by remember { mutableStateOf(TextFieldValue(value, TextRange(value.length))) }
    val shown = if (state.text == value) state else state.copy(text = value)
    Box(
        Modifier.fillMaxWidth().drawWithContent {
            drawContent()
            if (focused) {
                val h = 2.dp.toPx()
                drawRect(c.accent, Offset(0f, size.height - h), Size(size.width, h))
            }
        }.padding(top = 2.dp, bottom = 6.dp),
    ) {
        if (value.isEmpty() && placeholder.isNotEmpty()) Label(placeholder, TextRole.Title, c.faint, bold = true)
        BasicTextField(
            shown, { state = it; if (it.text != value) onChange(it.text) }, singleLine = true, readOnly = !enabled,
            textStyle = skin.style(TextRole.Title, if (enabled) c.text else c.faint, true),
            cursorBrush = SolidColor(c.text), interactionSource = source,
            modifier = Modifier.fillMaxWidth().then(if (focusRequester != null) Modifier.focusRequester(focusRequester) else Modifier)
                .spokenAs(fieldName(null, placeholder)).testTag(tag).submitOnEnter(true, enabled) {},
        )
    }
}

/**
 * A text box over a [TextFieldValue] (the note editor's title and body),
 * tagged [tag]. [framed] false draws no box in the Classic style (a title
 * line); [fieldModifier] goes on the text field itself (focus listeners).
 * Classic draws [classicPadding] inside a divider border when framed; the
 * whole box is at least [minHeight] high.
 */
@Composable
fun TextBox(
    value: TextFieldValue, onChange: (TextFieldValue) -> Unit, tag: String, modifier: Modifier = Modifier,
    placeholder: String = "", enabled: Boolean = true, singleLine: Boolean = true, minHeight: Dp = 0.dp,
    role: TextRole = TextRole.Detail, framed: Boolean = true, classicPadding: Dp = 0.dp,
    visualTransformation: VisualTransformation = VisualTransformation.None, fieldModifier: Modifier = Modifier,
    /** Fills the height [modifier] gives (the Notes body): the text scrolls inside it. */
    fillHeight: Boolean = false,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    FieldFrame(
        modifier, source, problem = false, multiLine = !singleLine, framed = framed,
        classic = if (framed) Modifier.border(1.dp, c.divider).padding(classicPadding) else Modifier,
        fluentMinHeight = skin.metrics.rowHeightDp,
    ) {
        if (value.text.isEmpty() && placeholder.isNotEmpty()) Label(placeholder, role, c.faint)
        BasicTextField(
            value, onChange, singleLine = singleLine, readOnly = !enabled,
            textStyle = skin.style(role, c.text), cursorBrush = SolidColor(c.text),
            visualTransformation = visualTransformation, interactionSource = source,
            // The field itself is tall, so a click anywhere in the box puts the cursor in it.
            modifier = Modifier.fillMaxWidth().heightIn(min = (minHeight - classicPadding * 2).coerceAtLeast(0.dp))
                .then(if (fillHeight) Modifier.fillMaxHeight() else Modifier)
                .spokenAs(fieldName(null, placeholder)).then(fieldModifier).testTag(tag),
        )
    }
}

/** A text box's name to screen readers: [name], else its [FieldRow]'s label, else [placeholder] (null if none). */
@Composable
internal fun fieldName(name: String?, placeholder: String): String? = name ?: LocalFieldName.current ?: placeholder.ifEmpty { null }

/** [name] as the box's content description, when there is one. */
internal fun Modifier.spokenAs(name: String?): Modifier = if (name == null) this else semantics { contentDescription = name }

/** Enter (on a one-line box) calls [onSubmit] instead of reaching the field. */
internal fun Modifier.submitOnEnter(singleLine: Boolean, enabled: Boolean, onSubmit: () -> Unit): Modifier = onPreviewKeyEvent {
    if (singleLine && it.type == KeyEventType.KeyDown && (it.key == Key.Enter || it.key == Key.NumPadEnter)) {
        if (enabled) onSubmit()
        true
    } else {
        false
    }
}

/**
 * What surrounds a text field: [classic] as it always was, or the Fluent
 * box (rounded, the control fill, a line along the bottom that turns into a
 * thicker accent line while the field has the focus, the today colour for a
 * [problem]). [framed] false keeps a Fluent title line frameless too.
 */
@Composable
internal fun FieldFrame(
    modifier: Modifier, source: MutableInteractionSource, problem: Boolean, multiLine: Boolean, classic: Modifier,
    fluentMinHeight: Dp, framed: Boolean = true, content: @Composable BoxScope.() -> Unit,
) {
    val skin = LocalSkin.current
    if (!skin.fluent) return Box(modifier.then(classic), content = content)
    if (!framed) return Box(modifier.heightIn(min = fluentMinHeight), contentAlignment = Alignment.CenterStart, content = content)
    val c = skin.colors
    val focused by source.collectIsFocusedAsState()
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp)
    val line = when {
        problem -> c.today
        focused -> c.accent
        else -> c.faint
    }
    val lineHeight = if (focused || problem) 2.dp else 1.dp
    Box(
        modifier.heightIn(min = fluentMinHeight).clip(shape).background(c.background)
            .border(1.dp, if (problem) c.today else c.divider, shape)
            .drawWithContent {
                drawContent()
                val h = lineHeight.toPx()
                drawRect(line, Offset(0f, size.height - h), Size(size.width, h))
            }
            .padding(horizontal = skin.metrics.lDp - skin.metrics.xsDp, vertical = skin.metrics.sDp + skin.metrics.xsDp),
        contentAlignment = if (multiLine) Alignment.TopStart else Alignment.CenterStart,
        content = content,
    )
}
