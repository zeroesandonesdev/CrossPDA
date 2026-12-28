package org.crosspda.hub.desktop

import java.io.File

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

/**
 * Deletes each test folder. A file written during the delete makes a
 * folder's own delete fail, so it is tried again for up to 5 s. Folders
 * still there afterwards fail the test, naming them.
 */
fun deleteFolders(folders: List<File>) {
    for (f in folders) {
        val until = System.currentTimeMillis() + 5_000
        while (!f.deleteRecursively() && f.exists() && System.currentTimeMillis() < until) Thread.sleep(50)
    }
    val left = folders.filter { it.exists() }
    check(left.isEmpty()) { "test folders left behind: $left" }
}
