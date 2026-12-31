package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.DOWNLOAD_MODE_STEPS
import org.crosspda.hub.desktop.FIRMWARE_DONT_EXIT
import org.crosspda.hub.desktop.FIRMWARE_PLUG_IN
import org.crosspda.hub.desktop.FIRMWARE_PREPARING
import org.crosspda.hub.desktop.FIRMWARE_REINSTALL_QUESTION
import org.crosspda.hub.desktop.FIRMWARE_REINSTALL_TEXT
import org.crosspda.hub.desktop.FIRMWARE_REINSTALL_WHEN
import org.crosspda.hub.desktop.FIRMWARE_SYNC_HELD
import org.crosspda.hub.desktop.FIRMWARE_WAITING_FOR_SYNC
import org.crosspda.hub.desktop.FileChooser
import org.crosspda.hub.desktop.FinishKind
import org.crosspda.hub.desktop.FirmwareController
import org.crosspda.hub.desktop.FirmwareKind
import org.crosspda.hub.desktop.FirmwareSource
import org.crosspda.hub.desktop.FlashPhase
import org.crosspda.hub.desktop.FlashStep
import org.crosspda.hub.desktop.ReleaseLookup
import org.crosspda.hub.desktop.formatMegabytes
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.BusyBar
import org.crosspda.hub.desktop.ui.components.DIALOG_BUTTON_MIN_WIDTH
import org.crosspda.hub.desktop.ui.components.DialogCard
import org.crosspda.hub.desktop.ui.components.DialogWindow
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.ModalScrim
import org.crosspda.hub.desktop.ui.components.ProblemText
import org.crosspda.hub.desktop.ui.components.ProgressBar
import org.crosspda.hub.desktop.ui.components.QUESTION_WIDTH
import org.crosspda.hub.desktop.ui.components.RadioList
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// "Update firmware..." (hub-firmware-update task 4.1), drawn from the
// FirmwareController: the firmware (the newest release or a chosen file),
// the X4 Pro's port, the progress, and Update; Reinstall everything asks
// first on its own card. Skin metrics only.

/**
 * The page, on the window's dialog layer while [FirmwareController.isOpen].
 * It can't be closed while writing; Cancel works until writing starts.
 */
@Composable
fun FirmwareDialog(fw: FirmwareController, files: FileChooser) {
    if (!fw.isOpen) return
    val button = DIALOG_BUTTON_MIN_WIDTH.dp
    val finished = fw.phase as? FlashPhase.Finished
    DialogWindow(
        title = "Update firmware",
        tag = "firmware",
        // Escape reaches this card first: with the question open it answers Cancel.
        onClose = { if (fw.askingReinstall) fw.cancelReinstall() else fw.close() },
        closeEnabled = fw.canClose,
        // The focus comes back to the page each time the Reinstall question closes.
        refocus = fw.questionClosed,
        message = {
            if (fw.exitRefused) MessageBar(FIRMWARE_DONT_EXIT, "firmware-dont-exit", MessageKind.Problem)
            fw.toolProblem?.let { MessageBar(it, "firmware-tool", MessageKind.Problem) }
            if (finished != null) {
                MessageBar(finished.message, "firmware-result", if (finished.kind == FinishKind.Failed) MessageKind.Problem else MessageKind.Info) {
                    if (finished.kind != FinishKind.Done && fw.lastAction != null) ActionLink("Try again", "firmware-try-again", fw::tryAgain)
                }
            }
        },
        footerStart = {
            ActionLink("Reinstall everything\u2026", "firmware-reinstall", fw::askReinstall, enabled = fw.canReinstall)
        },
        footerEnd = {
            if (fw.busy) ActionLink("Cancel", "firmware-cancel", fw::cancel, enabled = fw.canCancel, minWidth = button)
            else ActionLink("Close", "firmware-close", fw::close, minWidth = button)
            ActionLink("Update", "firmware-update", fw::update, enabled = fw.canUpdate, primary = true, minWidth = button)
        },
        over = { if (fw.askingReinstall) ReinstallQuestion(fw) },
    ) {
        SourceSection(fw, files)
        DeviceSection(fw)
        if (fw.busy || finished?.detail?.isNotEmpty() == true) ProgressSection(fw)
    }
}

/** The firmware: the newest release or a chosen file, with the file's checks. */
@Composable
private fun SourceSection(fw: FirmwareController, files: FileChooser) {
    val p = LocalSkin.current.colors
    FieldGroup("Firmware", "firmware-source", actions = {
        ActionLink("Choose a file\u2026", "firmware-choose", { files.openFirmware()?.let(fw::fileChosen) }, enabled = !fw.busy)
    }) {
        val chosen = fw.chosen
        val fileLine = when {
            fw.checkingFile -> "File: checking\u2026"
            chosen != null -> "File: ${chosen.checked.summary}" + if (chosen.kind == FirmwareKind.Factory) " (full image)" else ""
            else -> "File: none chosen"
        }
        val releaseLine = when (val r = fw.release) {
            null -> "Newest release: looking\u2026"
            ReleaseLookup.NotConfigured -> null
            is ReleaseLookup.Found -> "Newest release: version ${r.release.version}, ${formatMegabytes(r.release.size)}"
            is ReleaseLookup.Failed -> "Newest release: ${r.message}"
        }
        if (releaseLine == null) {
            Label(fileLine, TextRole.Detail, tag = "firmware-file")
        } else {
            RadioList(listOf(releaseLine, fileLine), if (fw.source == FirmwareSource.Release) 0 else 1, "firmware-sources", enabled = !fw.busy) {
                fw.chooseSource(if (it == 0) FirmwareSource.Release else FirmwareSource.File)
            }
            if (fw.release is ReleaseLookup.Failed) {
                Row { ActionLink("Look again", "firmware-release-again", fw::lookForRelease, enabled = !fw.busy) }
            }
        }
        if (chosen != null && !fw.checkingFile && fw.source == FirmwareSource.File) {
            chosen.checked.problem?.let { ProblemText(it, "firmware-file-problem") }
            chosen.checked.warning?.let { Label(it, TextRole.Detail, tag = "firmware-file-warning") }
        }
        // Why a button is greyed, when nothing else on the page says it.
        if (!fw.busy) fw.otherReasons.forEachIndexed { i, why -> Label(why, TextRole.Detail, p.secondary, tag = "firmware-reason-$i") }
        Label("Update writes the app. Reinstall everything writes the whole firmware. Both keep your books, settings, Wi-Fi and pairings.", TextRole.Small, p.secondary)
    }
}

/** The X4 Pro's port, or how to connect it (D5). */
@Composable
private fun DeviceSection(fw: FirmwareController) {
    val skin = LocalSkin.current
    val p = skin.colors
    FieldGroup("X4 Pro", "firmware-device", actions = {
        ActionLink("Look again", "firmware-ports-again", fw::lookForPorts, enabled = !fw.busy)
    }) {
        val ports = fw.ports
        when {
            ports == null -> Label("Looking for the X4 Pro\u2026", TextRole.Detail, p.secondary, tag = "firmware-ports-looking")
            ports.isEmpty() -> {
                Label(FIRMWARE_PLUG_IN, tag = "firmware-plug-in")
                if (!fw.showSteps) Row { ActionLink("It is plugged in", "firmware-plugged-in", fw::pluggedIn) }
            }
            ports.size == 1 -> Label("Connected on ${ports[0]}", tag = "firmware-port")
            else -> Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
                Label("Port", TextRole.Detail)
                DropDown(ports, ports.indexOf(fw.port).coerceAtLeast(0), "firmware-port-list", { fw.choosePort(ports[it]) }, enabled = !fw.busy)
            }
        }
        if (fw.showSteps) {
            Column(Modifier.testTag("firmware-steps"), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
                Label("If the hub can't reach it, start it in download mode:", TextRole.Detail, bold = true)
                DOWNLOAD_MODE_STEPS.forEachIndexed { i, step -> Label("${i + 1}. $step", TextRole.Detail) }
            }
        }
    }
}

/** The steps and percent while it runs; esptool's own text after a failure. */
@Composable
private fun ProgressSection(fw: FirmwareController) {
    val skin = LocalSkin.current
    val p = skin.colors
    FieldGroup("Progress", "firmware-progress") {
        when (val ph = fw.phase) {
            is FlashPhase.Downloading -> {
                val percent = if (ph.total > 0) (ph.received * 100 / ph.total).toInt() else 0
                Label("Downloading $percent%", tag = "firmware-downloading")
                ProgressBar(percent, Modifier.fillMaxWidth())
            }
            FlashPhase.Preparing -> {
                Label(FIRMWARE_PREPARING, tag = "firmware-preparing")
                BusyBar(Modifier.fillMaxWidth())
            }
            FlashPhase.WaitingForSync -> {
                Label(FIRMWARE_WAITING_FOR_SYNC, tag = "firmware-waiting")
                BusyBar(Modifier.fillMaxWidth())
            }
            is FlashPhase.Writing -> {
                Steps(ph.progress.step, ph.progress.percent)
                if (ph.progress.step == FlashStep.Writing) ProgressBar(ph.progress.percent, Modifier.fillMaxWidth()) else BusyBar(Modifier.fillMaxWidth())
                if (ph.progress.step != FlashStep.Connecting) Label("Don't unplug the X4 Pro.", TextRole.Detail, bold = true)
            }
            is FlashPhase.Finished -> Details(ph.detail)
            FlashPhase.Idle -> {}
        }
        if (fw.busy) Label(FIRMWARE_SYNC_HELD, TextRole.Small, p.secondary)
    }
}

/** Connecting, Writing (with its percent), Checking, Restarting: done ones plain, the current one bold, later ones faint. */
@Composable
private fun Steps(now: FlashStep, percent: Int) {
    val skin = LocalSkin.current
    val p = skin.colors
    Row(Modifier.testTag("firmware-step-line"), horizontalArrangement = Arrangement.spacedBy(skin.metrics.lDp)) {
        for (step in FlashStep.entries) {
            val text = if (step == FlashStep.Writing && now == FlashStep.Writing) "Writing $percent%" else step.name
            val color = when {
                step == now -> p.text
                step.ordinal < now.ordinal -> p.secondary
                else -> p.faint
            }
            // A screen reader hears which step is under way.
            val current = if (step == now) Modifier.semantics { stateDescription = "Current step" } else Modifier
            Label(text, TextRole.Detail, color, bold = step == now, tag = if (step == now) "firmware-step-now" else null, modifier = current)
        }
    }
}

/** esptool's text behind a toggle. */
@Composable
private fun Details(detail: String) {
    if (detail.isEmpty()) return
    var shown by remember(detail) { mutableStateOf(false) }
    Row { ActionLink(if (shown) "Hide details" else "Details", "firmware-details", { shown = !shown }) }
    if (shown) Label(detail, TextRole.Small, tag = "firmware-detail")
}

/**
 * "Reinstall everything?" on its own card over the page, inside the page's
 * focus group; Cancel, the close mark or Escape (which the page's card sees
 * first) go back to the page.
 */
@Composable
private fun ReinstallQuestion(fw: FirmwareController) {
    val skin = LocalSkin.current
    // The focus starts on Cancel, the answer that changes nothing.
    val cancelFocus = remember { FocusRequester() }
    ModalScrim(initialFocus = cancelFocus) {
        DialogCard(
            tag = "reinstall-confirm",
            onClose = fw::cancelReinstall,
            width = QUESTION_WIDTH.dp,
            header = {
                Column(Modifier.padding(bottom = skin.metrics.mDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    Label(FIRMWARE_REINSTALL_QUESTION, TextRole.Body, bold = true, tag = "reinstall-confirm-title")
                    Label(FIRMWARE_REINSTALL_TEXT, TextRole.Detail, tag = "reinstall-confirm-text")
                    Label(FIRMWARE_REINSTALL_WHEN, TextRole.Detail, LocalSkin.current.colors.secondary)
                }
            },
            footerEnd = {
                ActionLink("Reinstall everything", "reinstall-yes", fw::confirmReinstall)
                Box(Modifier.focusRequester(cancelFocus)) { ActionLink("Cancel", "reinstall-no", fw::cancelReinstall) }
            },
        )
    }
}
