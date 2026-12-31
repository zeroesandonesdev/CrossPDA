package org.crosspda.hub.desktop

import org.crosspda.hub.net.HubEvent
import org.crosspda.hub.net.HubServer
import org.crosspda.hub.store.JvmBlobFiles
import org.crosspda.hub.store.AttachmentFiles
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.SystemWallClock
import org.crosspda.hub.store.tidyTasksWithBackup
import org.crosspda.hub.sync.HubSync
import java.io.File
import java.nio.channels.FileChannel
import java.nio.channels.FileLock
import java.nio.file.Files
import java.nio.file.StandardOpenOption
import java.nio.file.attribute.PosixFileAttributeView
import java.nio.file.attribute.PosixFilePermissions
import java.net.InetAddress
import java.net.NetworkInterface
import java.time.LocalDate

/**
 * The per-user store folder: `%APPDATA%\CrossPDA` on Windows,
 * `~/Library/Application Support/CrossPDA` on macOS, otherwise
 * `$XDG_DATA_HOME/crosspda` or `~/.local/share/crosspda`.
 * `CROSSPDA_HUB_DIR` overrides it (tests, a second hub on one PC).
 */
fun storeFolder(): File {
    System.getenv("CROSSPDA_HUB_DIR")?.takeIf { it.isNotBlank() }?.let { return File(it) }
    val os = System.getProperty("os.name").lowercase()
    val home = System.getProperty("user.home")
    return when {
        os.startsWith("windows") -> File(System.getenv("APPDATA") ?: "$home\\AppData\\Roaming", "CrossPDA")
        os.startsWith("mac") -> File(home, "Library/Application Support/CrossPDA")
        else -> File(System.getenv("XDG_DATA_HOME")?.takeIf { it.isNotBlank() } ?: "$home/.local/share", "crosspda")
    }
}

/** This PC's IPv4 addresses that a device on the network could reach. */
fun localAddresses(): List<String> = NetworkInterface.getNetworkInterfaces().toList()
    .filter { it.isUp && !it.isLoopback }
    .flatMap { it.inetAddresses.toList() }
    .filter { it.address.size == 4 }
    .map { it.hostAddress }

fun hubName(): String = runCatching { InetAddress.getLocalHost().hostName }.getOrNull()?.takeIf { it.isNotBlank() } ?: "Desktop"

/** Thrown when another hub already has this store folder open. */
class AlreadyRunning(folder: File) : Exception("CrossPDA Hub is already running with the store folder $folder. Close it first.")

/**
 * Owner-only access on POSIX systems (the folder holds the pairing keys):
 * the folder 700, the files in it 600. Windows' per-user %APPDATA% is
 * already private to the user.
 */
private fun ownerOnly(folder: File) {
    val path = folder.toPath()
    if (Files.getFileAttributeView(path, PosixFileAttributeView::class.java) == null) return
    runCatching { Files.setPosixFilePermissions(path, PosixFilePermissions.fromString("rwx------")) }
    folder.listFiles()?.filter { it.isFile }?.forEach {
        runCatching { Files.setPosixFilePermissions(it.toPath(), PosixFilePermissions.fromString("rw-------")) }
    }
}

/**
 * Locks the store folder, opens the store and its sync file and starts
 * listening. Throws [AlreadyRunning] if another hub holds the folder, or
 * an exception with a readable message on any other failure. Blocking: call
 * it off the UI thread.
 */
class HubService(val folder: File, onEvent: (HubEvent) -> Unit) {
    val store: PimStore
    val sync: HubSync
    val server: HubServer
    /** The attachments' bytes beside the log (pim-projects D8). */
    val attachments: AttachmentFiles
    private val lockChannel: FileChannel
    private val lock: FileLock

    init {
        check(folder.isDirectory || folder.mkdirs()) { "Can't create $folder" }
        ownerOnly(folder)
        lockChannel = FileChannel.open(File(folder, "hub.lock").toPath(), StandardOpenOption.CREATE, StandardOpenOption.WRITE)
        lock = runCatching { lockChannel.tryLock() }.getOrNull() ?: run {
            lockChannel.close()
            throw AlreadyRunning(folder)
        }
        try {
            store = PimStore(JvmFiles(), SystemWallClock, SecureRandomSource, folder.path)
            val opened = store.open()
            check(opened.log.status != Log.OpenStatus.Failed) { "Can't open the store in $folder" }
            // Before anything can write: tidies files/ and empties open/, only after a clean open (D8).
            attachments = AttachmentFiles(JvmBlobFiles(), folder.path, SecureRandomSource)
            runCatching { attachments.tidyAfterOpen(store, opened) }.onFailure { System.err.println("CrossPDA Hub: files not tidied: $it") }
            tidyTasksAtOpen(store, opened)
            val peers = SyncFile(JvmFiles(), folder.path, store.clock) { store.copyId }
            check(peers.open()) { "Can't open the sync file in $folder" }
            ownerOnly(folder)
            sync = HubSync(store, peers, { java.time.LocalTime.now().toSecondOfDay() }) {
                LocalDate.now().let { it.year * 10000 + it.monthValue * 100 + it.dayOfMonth }
            }
            sync.onLog = { System.err.println("CrossPDA Hub: $it") }
            server = HubServer(sync, hubName(), SecureRandomSource, onEvent = onEvent)
            server.start()
        } catch (e: Exception) {
            lock.release(); lockChannel.close()
            throw e
        }
    }

    /** Stops listening, lets running sessions record their end, then releases the folder. */
    fun stop() {
        server.stop()
        ownerOnly(folder)
        runCatching { lock.release() }
        runCatching { lockChannel.close() }
    }
}

/**
 * The one-time tidy of tasks-without-notebooks (D4) at open: an "update"
 * backup of the store first when it will split items (in `backups`, as the
 * device writes before its own splitting tidy), then the tidy. If the backup
 * fails, nothing is tidied until the next start. Skipped, and logged, after
 * an unfinished restore or with damaged fields ([opened]).
 */
internal fun tidyTasksAtOpen(store: PimStore, opened: PimStore.OpenResult, now: java.time.LocalDateTime = java.time.LocalDateTime.now()) {
    // Old and restored records mixed: the restore run again tidies when it is Done. Damaged fields: left for the
    // owner to see as they are, not rewritten by a tidy.
    if (opened.restoreUnfinished) return System.err.println("CrossPDA Hub: a restore is unfinished; tasks are tidied once it is done")
    if (opened.damagedFields > 0) return System.err.println("CrossPDA Hub: ${opened.damagedFields} damaged fields; tasks are not tidied at this start")
    val date = now.year * 10000 + now.monthValue * 100 + now.dayOfMonth
    when (val failed = store.tidyTasksWithBackup(date, now.toLocalTime().toSecondOfDay())) {
        null -> System.err.println("CrossPDA Hub: no backup before tidying tasks; they are tidied at the next start")
        0 -> {}
        else -> System.err.println("CrossPDA Hub: $failed task tidy steps failed; they are tried again at the next start")
    }
}
