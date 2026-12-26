package org.crosspda.hub.desktop

import androidx.compose.runtime.SnapshotMutationPolicy

/**
 * Compose drops a change applied while a window is first being composed, so
 * that window can keep showing older values. An owner of states written off
 * the UI thread gives them [policy] and, once the window is composed, writes
 * every value again inside [all]: equal values count as changes there, so
 * whatever the first frame read is drawn again. Elsewhere equal values are
 * skipped as usual.
 */
class Republisher {
    @Volatile private var on = false

    fun <T> policy(): SnapshotMutationPolicy<T> = object : SnapshotMutationPolicy<T> {
        override fun equivalent(a: T, b: T) = !on && a == b
    }

    /** Runs [write] (which rewrites the states) with equal values counting as changes. Callers serialise it. */
    fun <R> all(write: () -> R): R {
        on = true
        try {
            return write()
        } finally {
            on = false
        }
    }
}
