package org.crosspda.hub.store

/** Regular backups kept in the store's `backups` folder, as on the device (PimStore.h kMaxBackups). */
const val MAX_BACKUPS = 4

private const val UPDATE_SUFFIX = "-update.log"

/** "YYYY-MM-DD-HHMMSS.log" for a local date (YYYYMMDD) and second of the day, as the device names backups. */
fun backupName(localDate: Int, localSeconds: Int): String {
    fun two(n: Int) = n.toString().padStart(2, '0')
    return "${localDate / 10000}".padStart(4, '0') + "-${two(localDate / 100 % 100)}-${two(localDate % 100)}-" +
        "${two(localSeconds / 3600)}${two(localSeconds / 60 % 60)}${two(localSeconds % 60)}.log"
}

/** A device backup name: YYYY-MM-DD-HHMMSS.log, or YYYY-MM-DD-HHMMSS-update.log (PimBackup.cpp isBackupName). */
fun isBackupName(name: String): Boolean {
    val plain = name.length == 21 && name.endsWith(".log")
    val update = name.length == 17 + UPDATE_SUFFIX.length && name.endsWith(UPDATE_SUFFIX)
    if (!plain && !update) return false
    return (0 until 17).all { i -> if (i == 4 || i == 7 || i == 10) name[i] == '-' else name[i] in '0'..'9' }
}

private fun isUpdateBackup(name: String) = name.length == 17 + UPDATE_SUFFIX.length && name.endsWith(UPDATE_SUFFIX)

/** The folder this store keeps its own backups in: `<store>/backups`, as on the device. */
val PimStore.backupDir: String get() = "$dir/backups"

/** `restore.unfinished` was left by a cut restore: what it names (the backup restored), or null. */
fun PimStore.unfinishedRestore(): String? =
    files.readAll(restoreUnfinishedPath)?.decodeToString()?.lineSequence()?.first()

/** The records a cut restore listed to keep (its later lines), so a retry keeps them too. */
fun PimStore.unfinishedRestoreKeeps(): Set<RecordId> =
    files.readAll(restoreUnfinishedPath)?.decodeToString()?.lines()?.drop(1)?.mapNotNull { RecordId.parse(it) }?.toSet().orEmpty()

/** This store's complete backups, newest name first (a power cut can leave a partial file under a backup name). */
fun PimStore.backups(): List<String> = backupFiles(completeOnly = true)

private fun PimStore.backupFiles(completeOnly: Boolean): List<String> {
    val names = files.list(backupDir)?.filter(::isBackupName) ?: return emptyList()
    return names.filter { !completeOnly || isCompleteBackup("$backupDir/$it") }.sortedDescending()
}

private fun PimStore.isCompleteBackup(path: String): Boolean = files.readAll(path)?.let { Log.readSnapshot(it) } != null

/** A backup of the whole store as bytes, in the device's format (the hub's Backup… to a chosen file), or null. */
fun PimStore.backupSnapshot(): ByteArray? = log.backupBytes()

/** The bytes of one of this store's backups, or null. */
fun PimStore.backupBytes(name: String): ByteArray? = if (isBackupName(name)) files.readAll("$backupDir/$name") else null

/**
 * Writes a backup of the whole store to `<store>/backups/<name>` (the device's
 * format: the same content as a compaction, generation 0) and keeps the newest
 * [MAX_BACKUPS]. Returns the name, or null if it couldn't be written (the name
 * is taken, the clock is not a date, or the disk failed).
 */
fun PimStore.backupNow(localDate: Int, localSeconds: Int): String? {
    val name = writeBackupFile(localDate, localSeconds) ?: return null
    pruneBackups(name, null)
    return name
}

/**
 * An "update" backup (`YYYY-MM-DD-HHMMSS-update.log`, as the device writes
 * before an install and before a tidy that splits items,
 * tasks-without-notebooks D4): the newest two are kept, apart from the
 * regular ones. The name, or null if it couldn't be written.
 */
fun PimStore.updateBackupNow(localDate: Int, localSeconds: Int): String? {
    val name = writeBackupFile(localDate, localSeconds, UPDATE_SUFFIX) ?: return null
    pruneBackups(name, null)
    return name
}

/**
 * The one-time tidy (tasks-without-notebooks D4) with the device's backup
 * rule: an update backup first when it will split items; if that can't be
 * written, the splits wait for the next run (null) and nothing is tidied.
 * Returns the steps that failed.
 */
fun PimStore.tidyTasksWithBackup(localDate: Int, localSeconds: Int): Int? {
    if (!writable) return 0
    if (tidyNeedsSplit() && updateBackupNow(localDate, localSeconds) == null) return null
    return tidyTasks()
}

private fun PimStore.writeBackupFile(localDate: Int, localSeconds: Int, suffix: String = ".log"): String? {
    if (!isValidDate(localDate) || localSeconds !in 0 until 24 * 60 * 60) return null
    if (!files.makeDirs(backupDir)) return null
    val name = backupName(localDate, localSeconds).removeSuffix(".log") + suffix
    return if (log.writeBackup("$backupDir/$name")) name else null
}

/**
 * As PimBackup.cpp pruneBackups: keeps [keepA] and [keepB] and the newest
 * complete ones up to the limit; a failed delete leaves an extra file.
 */
private fun PimStore.pruneBackups(keepA: String?, keepB: String?) {
    val kept = IntArray(2)
    fun kind(n: String) = if (isUpdateBackup(n)) 1 else 0
    keepA?.let { kept[kind(it)]++ }
    keepB?.takeIf { it != keepA }?.let { kept[kind(it)]++ }
    for (name in backupFiles(completeOnly = false)) {
        if (name == keepA || name == keepB) continue
        val k = kind(name)
        if (kept[k] < (if (k == 1) 2 else MAX_BACKUPS) && isCompleteBackup("$backupDir/$name")) kept[k]++ else files.remove("$backupDir/$name")
    }
}

/**
 * Restores [backup] (a whole backup file, from this store's folder or the
 * device's card) in [mode], as PimBackup.cpp restoreBackup does: a damaged
 * backup is refused before anything is written, then the current data is saved
 * as a safety backup (refused if that fails), then [restore] runs, writing
 * `restore.unfinished` holding [label] around the writes. Returns the status and
 * the safety backup's name.
 */
fun PimStore.restoreBackup(
    backup: ByteArray, mode: RestoreMode, label: String, localDate: Int, localSeconds: Int,
    keep: Set<RecordId> = emptySet(), beforeRestore: (safety: String) -> Boolean = { true },
): Pair<RestoreStatus, String?> {
    if (!writable || Log.readSnapshot(backup) == null) return RestoreStatus.Refused to null
    val safety = writeBackupFile(localDate, localSeconds) ?: return RestoreStatus.Refused to null
    // The chosen backup, if it is one of this store's own, is kept until the restore is done (PimBackup.cpp).
    val chosen = label.substringAfterLast('/').substringAfterLast('\\').takeIf { isOwnBackup(label, it) }
    if (!beforeRestore(safety)) {
        pruneBackups(safety, chosen)
        return RestoreStatus.Refused to safety
    }
    // A cut restore's keeps only when this finishes that same restore.
    val earlier = if (unfinishedRestore() == label) unfinishedRestoreKeeps() else emptySet()
    val status = restore(backup, mode, label, keep + earlier)
    pruneBackups(safety, chosen.takeIf { status != RestoreStatus.Done })
    return status to safety
}

/** [label] (a path or a bare name) names [name] in this store's `backups` folder. */
private fun PimStore.isOwnBackup(label: String, name: String): Boolean {
    if (!isBackupName(name)) return false
    val folder = label.dropLast(name.length).trimEnd('/', '\\')
    return folder.isEmpty() || folder.replace('\\', '/') == backupDir.replace('\\', '/')
}
