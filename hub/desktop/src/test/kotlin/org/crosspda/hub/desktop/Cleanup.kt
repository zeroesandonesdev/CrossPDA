package org.crosspda.hub.desktop

// Test clean-up shared by the classes that open an AppModel.

/** How long a clean-up waits for a model's queued work before going on. */
private const val CLEANUP_WAIT_SECONDS = 5L

/**
 * Lets [model]'s queued work finish, so nothing writes to its folder after
 * the folder is deleted, then closes it. A stuck job is waited on for
 * [CLEANUP_WAIT_SECONDS] at most, so a clean-up never hangs the test JVM.
 */
fun closeModel(model: AppModel) {
    runCatching { model.awaitIdle(CLEANUP_WAIT_SECONDS) }
    runCatching { model.close() }
}
