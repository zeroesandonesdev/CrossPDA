package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.disabled
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// The Contacts alphabet strip (design D8): A to Z and # down the table's edge.
// Letters with nobody are greyed; a short window shows groups (ABC, DEF...).

/** A to Z, then # for everything else. */
const val ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZ#"

/** The strip letter for [name]: its first letter without accents, upper case, or # for anything else. */
fun stripLetter(name: String): Char {
    val first = foldForJump(name.trimStart()).firstOrNull()?.uppercaseChar() ?: return '#'
    return if (first in 'A'..'Z') first else '#'
}

/**
 * The strip's entries when [fits] entries fit: single letters when all 27
 * do, otherwise the fewest groups of equal size that fit (at least 2).
 */
fun stripGroups(fits: Int): List<String> {
    if (fits >= ALPHABET.length) return ALPHABET.map { it.toString() }
    val slots = fits.coerceAtLeast(2)
    val size = (ALPHABET.length + slots - 1) / slots
    return ALPHABET.chunked(size)
}

/** How a group is labelled: "ABC" up to three letters, "A-E" beyond. */
fun groupLabel(group: String): String = if (group.length <= 3) group else "${group.first()}-${group.last()}"

/** Height of one strip entry in dp. */
private const val ENTRY_HEIGHT = 16f

/**
 * The strip, tagged [tag]; entries are tagged "[tag]-<group>". [present] holds
 * the letters with at least one row; [onPick] gets the group's letters.
 */
@Composable
fun AlphabetStrip(present: Set<Char>, tag: String, modifier: Modifier = Modifier, onPick: (String) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    BoxWithConstraints(modifier.width(28.dp).fillMaxHeight().testTag(tag)) {
        val fits = (maxHeight.value / ENTRY_HEIGHT).toInt()
        val groups = stripGroups(fits)
        Column(Modifier.fillMaxHeight().padding(vertical = skin.metrics.xsDp), verticalArrangement = Arrangement.SpaceEvenly) {
            for (g in groups) {
                val any = g.any { it in present }
                Box(
                    Modifier.fillMaxWidth().clickable(enabled = any) { onPick(g) }
                        .semantics { if (!any) disabled() }.testTag("$tag-$g"),
                    contentAlignment = Alignment.Center,
                ) {
                    Label(groupLabel(g), TextRole.Caption, if (any) legibleText(c.accent, c.background, c) else c.faint, bold = any)
                }
            }
        }
    }
}

/** The first index whose name's strip letter is in [group]; -1 if none. */
fun stripIndex(names: List<String>, group: String): Int = names.indexOfFirst { stripLetter(it) in group }
