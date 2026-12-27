package org.crosspda.hub.net

import java.util.concurrent.Executors
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit

/** Sync automatically: how long after the last saved change Go goes out (design D14). */
const val AUTO_SYNC_DELAY_MS = 5_000L

/**
 * Sync automatically (hub-desktop-redesign 11.4): [go] runs [delayMs] after
 * the last [changed], on this object's own timer thread; each change starts
 * the wait again. Nothing is planned or sent while [enabled] is false.
 * [changed] never blocks, so HubSync may call it under its monitor.
 */
class AutoSyncGo(
    private val enabled: () -> Boolean,
    private val delayMs: Long = AUTO_SYNC_DELAY_MS,
    private val go: () -> Unit,
) : AutoCloseable {
    private val timer = Executors.newSingleThreadScheduledExecutor { r -> Thread(r, "hub-auto-sync").apply { isDaemon = true } }
    private var pending: ScheduledFuture<*>? = null

    /** A change was saved on the desktop. */
    fun changed() {
        if (!enabled()) return
        synchronized(this) {
            pending?.cancel(false)
            pending = runCatching { timer.schedule({ if (enabled()) go() }, delayMs, TimeUnit.MILLISECONDS) }.getOrNull()
        }
    }

    override fun close() {
        timer.shutdownNow()
    }
}
