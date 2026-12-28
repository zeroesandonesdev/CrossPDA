package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.ActionButton
import org.crosspda.hub.desktop.ui.components.ModalScrim
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.ui.Alignment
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
fun BackupSection(model: AppModel, files: FileChooser, enabled: Boolean, openRestore: (RestoreStep) -> Unit) {
    val p = LocalSkin.current.colors
    Column(Modifier.testTag("backup-section"), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Label("Backup", TextRole.Heading)
            Spacer(Modifier.weight(1f))
            ActionButton("Back up…", "backup", enabled = enabled) { startBackup(model, files) }
            ActionButton("Restore…", "restore", enabled = enabled) { openRestore(RestoreStep.Choose(null)) }
        }
        val last = model.lastBackup
        Label(last?.let { (name, at) -> "Last backup ${model.shortTime(at)}: $name" } ?: "No backup made since the hub started", TextRole.Detail, p.secondary, tag = "last-backup")
        model.restoreUnfinished?.let { name ->
            Column(Modifier.padding(vertical = 4.dp).testTag("restore-unfinished"), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Label(RESTORE_UNFINISHED, TextRole.Small, p.secondary)
                ActionButton("Restore again…", "restore-again", enabled = enabled) {
                    openRestore(RestoreStep.Choose(model.restoreAgainFile(name).takeIf { it.isFile }))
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
    ModalScrim {
        Column(
            Modifier.width(440.dp).background(p.background).border(1.dp, p.secondary).padding(20.dp).testTag("restore-dialog"),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            when (step) {
                is RestoreStep.Choose -> {
                    Label("Restore", TextRole.Title, bold = true)
                    step.file?.let { Label("From ${it.name}", TextRole.Detail, p.secondary) }
                    ActionButton("Restore from backup", "restore-mode-backup") { pick(step.file, RestoreMode.FromBackup) }
                    Label(RESTORE_BACKUP_HINT, TextRole.Detail, p.secondary)
                    ActionButton("Restore latest", "restore-mode-latest") { pick(step.file, RestoreMode.Latest) }
                    Label(RESTORE_LATEST_HINT, TextRole.Detail, p.secondary)
                    ActionButton("Cancel", "restore-cancel", onClick = close)
                }
                is RestoreStep.Confirm -> {
                    Label(if (step.mode == RestoreMode.FromBackup) "Restore from backup" else "Restore latest", TextRole.Title, bold = true)
                    Label(step.file.name, TextRole.Detail, p.secondary, tag = "restore-file")
                    Label(
                        if (step.mode == RestoreMode.FromBackup) "Replace the organiser with this backup? The current data is saved as a backup first."
                        else "Bring back items deleted since this backup? The current data is saved as a backup first.",
                    )
                    Label(RESTORE_SYNC_NOTE, TextRole.Detail, bold = true, tag = "restore-sync-note")
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        ActionButton("Restore", "restore-ok") {
                            switchTo(RestoreStep.Running)
                            model.restoreFrom(step.file, step.mode) { r -> scope.launch { switchTo(RestoreStep.Result(restoreResultText(r))) } }
                        }
                        ActionButton("Cancel", "restore-cancel", onClick = close)
                    }
                }
                RestoreStep.Running -> Label(if (model.syncRunning) "Restoring after the sync ends..." else "Restoring...")
                is RestoreStep.Result -> {
                    Label("Restore", TextRole.Title, bold = true)
                    Box(Modifier.testTag("restore-result").semantics(mergeDescendants = true) {}) { Label(step.text) }
                    ActionButton("OK", "restore-done", primary = true, onClick = close)
                }
            }
        }
    }
}
