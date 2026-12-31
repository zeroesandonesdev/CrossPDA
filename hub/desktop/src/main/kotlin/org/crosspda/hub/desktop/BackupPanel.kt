package org.crosspda.hub.desktop

import androidx.compose.runtime.key
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.focusRequester
import androidx.compose.runtime.remember
import org.crosspda.hub.desktop.ui.components.DialogWindow
import org.crosspda.hub.desktop.ui.components.DIALOG_BUTTON_MIN_WIDTH
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.runtime.Composable
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import org.crosspda.hub.store.RestoreMode
import org.crosspda.hub.store.RestoreStatus
import org.crosspda.hub.store.backupName
import org.crosspda.hub.sync.HubRestoreResult
import java.awt.FileDialog
import java.awt.Frame
import java.io.File

// Backup and restore (hub-sync task 10.1). The wording follows the device's
// Restore screen (english.yaml STR_PIM_RESTORE_*), with "device" for "computer".

/** The OS file dialogs, behind an interface so tests can give paths. */
interface FileChooser {
    /** Where to save a backup, suggesting [defaultName]; null if cancelled. */
    fun saveFile(defaultName: String): File?

    /** A backup file to restore; null if cancelled. */
    fun openFile(): File?

    /** A firmware .bin for "Update firmware..."; null if cancelled. */
    fun openFirmware(): File? = null

    /** A file for a note's Attach file... (pim-projects D8), or Replace... ([replacing] names the one replaced); null if cancelled. */
    fun attachFile(replacing: String? = null): File? = null

    /** Where Save a copy... writes an attachment named [defaultName]; null if cancelled. */
    fun saveCopy(defaultName: String): File? = null

    /** Locate file...: the copy of [name] on this computer; null if cancelled. */
    fun locateFile(name: String): File? = null
}

/** The system's own file dialogs (java.awt.FileDialog: native on Windows and macOS). Call on the UI thread. */
class AwtFileChooser(private val parent: Frame?) : FileChooser {
    override fun saveFile(defaultName: String): File? = show(FileDialog(parent, "Save backup", FileDialog.SAVE).apply { file = defaultName })

    override fun openFile(): File? = show(
        FileDialog(parent, "Choose a backup", FileDialog.LOAD).apply {
            // The filter works on Linux and macOS; Windows takes the pattern as the file name.
            setFilenameFilter { _, name -> name.endsWith(".log") }
            file = "*.log"
        },
    )

    override fun openFirmware(): File? = show(
        FileDialog(parent, FIRMWARE_DIALOG_TITLE, FileDialog.LOAD).apply {
            setFilenameFilter { _, name -> name.lowercase().endsWith(".bin") }
            file = "*.bin"
        },
    )

    override fun attachFile(replacing: String?): File? =
        show(FileDialog(parent, if (replacing != null) "Replace \"$replacing\"" else ATTACH_DIALOG_TITLE, FileDialog.LOAD))

    override fun saveCopy(defaultName: String): File? = show(FileDialog(parent, SAVE_COPY_DIALOG_TITLE, FileDialog.SAVE).apply { file = defaultName })

    override fun locateFile(name: String): File? = show(FileDialog(parent, "Locate \"$name\"", FileDialog.LOAD).apply { file = name })

    private fun show(d: FileDialog): File? {
        d.isVisible = true
        val name = d.file ?: return null
        return File(d.directory, name)
    }
}

/** What the restore dialog shows. */
sealed class RestoreStep {
    /** The two modes; [file] already chosen (finishing a cut restore), else asked for after. */
    data class Choose(val file: File?) : RestoreStep()
    data class Confirm(val file: File, val mode: RestoreMode) : RestoreStep()
    data object Running : RestoreStep()
    data class Result(val text: String) : RestoreStep()
}

const val RESTORE_LATEST_HINT = "Brings back items deleted since a backup. Everything else stays as it is."
const val RESTORE_BACKUP_HINT = "Puts every item back as it was in a backup. Changes made since are undone; text typed on other copies is kept as conflict notes."
const val RESTORE_SYNC_NOTE = "The result is synced to your paired devices at their next sync."
const val RESTORE_UNFINISHED = "The restore stopped part way. Restore again to finish."
const val RESTORE_UNFINISHED_STATUS = "The restore stopped part way: File, Restore again\u2026 finishes it"

/** File > Back up… and the Sync page's Back up…: asks where, then saves; the result goes to the message line. */
fun startBackup(model: AppModel, files: FileChooser) {
    val (date, seconds) = model.localStamp()
    val file = files.saveFile(backupName(date, seconds)) ?: return
    model.backupTo(file) { saved, why -> model.notice(if (why == null) "Backed up to ${saved.name}" else "Backup not saved: $why") }
}

/** The Sync page's Backup section (design D12): Back up…, Restore…, the last backup, and the offer to finish a cut restore. */
@Composable
fun BackupSection(model: AppModel, files: FileChooser, enabled: Boolean, openRestore: (RestoreStep, refocus: () -> Boolean) -> Unit) {
    val skin = LocalSkin.current
    // The button that opened the restore dialog gets the focus back when it closes.
    val restoreFocus = remember { FocusRequester() }
    val againFocus = remember { FocusRequester() }
    fun focusOn(r: FocusRequester) = runCatching { r.requestFocus(FocusDirection.Enter) }.getOrDefault(false)
    val backToRestore = { focusOn(restoreFocus) }
    // Restore again is gone once the restore finishes: then Restore... has it.
    val backToAgain = { focusOn(againFocus) || focusOn(restoreFocus) }
    val p = skin.colors
    // A section of the Sync page with its buttons at the right (redesign 16.9).
    FieldGroup("Backup", "backup-section", actions = {
        ActionLink("Back up…", "backup", { startBackup(model, files) }, enabled = enabled)
        Box(Modifier.focusRequester(restoreFocus)) {
            ActionLink("Restore…", "restore", { openRestore(RestoreStep.Choose(null), backToRestore) }, enabled = enabled)
        }
    }) {
        val last = model.lastBackup
        Label(last?.let { (name, at) -> "Last backup ${model.shortTime(at)}: $name" } ?: "No backup made since the hub started", TextRole.Detail, p.secondary, tag = "last-backup")
        model.restoreUnfinished?.let { name ->
            Column(Modifier.testTag("restore-unfinished"), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                Label(RESTORE_UNFINISHED, TextRole.Small, p.secondary)
                Row(Modifier.focusRequester(againFocus)) {
                    ActionLink("Restore again…", "restore-again", { openRestore(RestoreStep.Choose(model.restoreAgainFile(name).takeIf { it.isFile }), backToAgain) }, enabled = enabled)
                }
            }
        }
    }
}

/** The result in the device's words, with what the hub adds: conflict notes made and the safety backup. */
fun restoreResultText(r: HubRestoreResult): String {
    val main = when (r.status) {
        RestoreStatus.Done -> "Restored. Paired devices get the change at the next sync."
        RestoreStatus.Refused -> r.reason?.let { "Not restored: $it." } ?: "Not restored: the backup is damaged, or the safety backup failed."
        RestoreStatus.Unfinished -> RESTORE_UNFINISHED
        RestoreStatus.Uncompacted -> "Restored. The hub could not tidy the store and tries again at the next start."
    }
    val extra = buildList {
        if (r.conflictNotesFailed > 0 && r.status == RestoreStatus.Refused) add("Text typed on other copies couldn't be kept as conflict notes, so nothing was replaced.")
        if (r.conflictNotes > 0 && r.status != RestoreStatus.Refused) add("Text typed on other copies was kept in ${r.conflictNotes} conflict note${if (r.conflictNotes == 1) "" else "s"}.")
        if (r.conflictNotesFailed > 0 && r.status != RestoreStatus.Refused) add("${r.conflictNotesFailed} conflict note${if (r.conflictNotesFailed == 1) "" else "s"} could not be saved.")
        if (r.safetyBackup != null) add("The data from before is in the hub folder's backups as ${r.safetyBackup}.")
        // The task tidy after the restore (tasks-without-notebooks D4); tried again at the next start.
        when (r.tidyFailed) {
            0 -> {}
            null -> add("Notes that are also tasks were not split yet: the backup before it could not be saved. The hub tries again at the next start.")
            else -> add("Some tasks could not be tidied. The hub tries again at the next start.")
        }
    }
    return (listOf(main) + extra).joinToString(" ")
}

/** The restore dialog over the window. */
@Composable
fun RestoreDialogBox(model: AppModel, files: FileChooser, step: RestoreStep, switchTo: (RestoreStep) -> Unit, close: () -> Unit) {
    val p = LocalSkin.current.colors
    val scope = rememberCoroutineScope()
    val pick: (File?, RestoreMode) -> Unit = { known, mode ->
        val file = known ?: files.openFile()
        if (file != null) switchTo(RestoreStep.Confirm(file, mode))
    }
    val running = step == RestoreStep.Running
    val button = DIALOG_BUTTON_MIN_WIDTH.dp
    val title = when (step) {
        is RestoreStep.Confirm -> if (step.mode == RestoreMode.FromBackup) "Restore from backup" else "Restore latest"
        else -> "Restore"
    }
    val okFocus = remember { FocusRequester() }
    // A fresh card for each step, so the focus starts again: on OK once the result is in.
    key(step::class) {
    DialogWindow(
        title = title,
        tag = "restore-dialog",
        onClose = close,
        // A running restore can't be cancelled: the card stays until it ends.
        closeEnabled = !running,
        initialFocus = okFocus.takeIf { step is RestoreStep.Result },
        footerEnd = {
            when (step) {
                is RestoreStep.Choose -> ActionLink("Cancel", "restore-cancel", close, minWidth = button)
                is RestoreStep.Confirm -> {
                    ActionLink("Cancel", "restore-cancel", close, minWidth = button)
                    // Replaces data, so not the accent button.
                    ActionLink("Restore", "restore-ok", {
                        switchTo(RestoreStep.Running)
                        model.restoreFrom(step.file, step.mode) { r -> scope.launch { switchTo(RestoreStep.Result(restoreResultText(r))) } }
                    }, minWidth = button)
                }
                RestoreStep.Running -> {}
                is RestoreStep.Result -> Box(Modifier.focusRequester(okFocus)) { ActionLink("OK", "restore-done", close, primary = true, minWidth = button) }
            }
        },
    ) {
        when (step) {
            is RestoreStep.Choose -> {
                step.file?.let { Label("From ${it.name}", TextRole.Detail, p.secondary) }
                FieldGroup("From a backup", "restore-group-backup", actions = {
                    ActionLink("Restore from backup", "restore-mode-backup", { pick(step.file, RestoreMode.FromBackup) })
                }) { Label(RESTORE_BACKUP_HINT, TextRole.Detail, p.secondary) }
                FieldGroup("Deleted items", "restore-group-latest", actions = {
                    ActionLink("Restore latest", "restore-mode-latest", { pick(step.file, RestoreMode.Latest) })
                }) { Label(RESTORE_LATEST_HINT, TextRole.Detail, p.secondary) }
            }
            is RestoreStep.Confirm -> {
                Label(step.file.name, TextRole.Detail, p.secondary, tag = "restore-file")
                Label(
                    if (step.mode == RestoreMode.FromBackup) "Replace the organiser with this backup? The current data is saved as a backup first."
                    else "Bring back items deleted since this backup? The current data is saved as a backup first.",
                )
                Label(RESTORE_SYNC_NOTE, TextRole.Detail, bold = true, tag = "restore-sync-note")
            }
            RestoreStep.Running -> Label(if (model.syncRunning) "Restoring after the sync ends..." else "Restoring...", tag = "restore-running")
            is RestoreStep.Result -> Box(Modifier.testTag("restore-result").semantics(mergeDescendants = true) {}) { Label(step.text) }
        }
    }
    }
}
