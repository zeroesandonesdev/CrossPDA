package org.crosspda.hub.desktop

// Values for the Common Item Dialog (ComFileDialog), kept free of JNA so they
// are tested on Linux. Checked against Windows SDK 10.0.26100.0: um/shobjidl_core.h
// (IDs, vtables, FILEOPENDIALOGOPTIONS, SIGDN), um/objbase.h (COINIT),
// shared/wtypesbase.h (CLSCTX) and shared/winerror.h (ERROR_CANCELLED).

/** Class and interface IDs (shobjidl_core.h). */
object ComIds {
    const val CLSID_FILE_OPEN_DIALOG = "DC1C5A9C-E88A-4DDE-A5A1-60F82A20AEF7"
    const val CLSID_FILE_SAVE_DIALOG = "C0B4E2F3-BA21-4773-8DBA-335EC946EB8B"
    const val IID_IFILE_OPEN_DIALOG = "D57C7288-D4AD-4768-BE02-9D969532D960"
    const val IID_IFILE_SAVE_DIALOG = "84BCCD23-5FDE-4CDB-AEA4-AF64B83D78AB"
}

/**
 * Vtable slots, counted through the inheritance in shobjidl_core.h:
 * IUnknown (0-2), IModalWindow::Show (3), then IFileDialog's methods in
 * declaration order (4-26); IShellItem after IUnknown (3-7).
 */
object ComSlots {
    const val RELEASE = 2 // IUnknown::Release
    const val SHOW = 3 // IModalWindow::Show(HWND)
    const val SET_FILE_TYPES = 4 // IFileDialog::SetFileTypes(UINT, const COMDLG_FILTERSPEC*)
    const val SET_FILE_TYPE_INDEX = 5 // IFileDialog::SetFileTypeIndex(UINT), 1-based
    const val SET_OPTIONS = 9 // IFileDialog::SetOptions(FILEOPENDIALOGOPTIONS)
    const val GET_OPTIONS = 10 // IFileDialog::GetOptions(FILEOPENDIALOGOPTIONS*)
    const val SET_FILE_NAME = 15 // IFileDialog::SetFileName(LPCWSTR)
    const val SET_TITLE = 17 // IFileDialog::SetTitle(LPCWSTR)
    const val GET_RESULT = 20 // IFileDialog::GetResult(IShellItem**)
    const val SET_DEFAULT_EXTENSION = 22 // IFileDialog::SetDefaultExtension(LPCWSTR)
    const val ITEM_GET_DISPLAY_NAME = 5 // IShellItem::GetDisplayName(SIGDN, LPWSTR*)
}

object ComFlags {
    const val COINIT_APARTMENTTHREADED = 0x2
    const val COINIT_DISABLE_OLE1DDE = 0x4
    const val CLSCTX_INPROC_SERVER = 0x1
    const val FOS_OVERWRITEPROMPT = 0x2
    const val FOS_NOCHANGEDIR = 0x8
    const val FOS_FORCEFILESYSTEM = 0x40
    const val FOS_PATHMUSTEXIST = 0x800
    const val FOS_FILEMUSTEXIST = 0x1000
    const val SIGDN_FILESYSPATH = 0x80058000.toInt()
    const val S_OK = 0
    const val S_FALSE = 1
    /** HRESULT_FROM_WIN32(ERROR_CANCELLED): the user closed the dialog. */
    const val HR_CANCELLED = 0x800704C7.toInt()
}

/** The 16 bytes of a GUID in memory: Data1, Data2, Data3 little-endian, then Data4 as written. */
fun guidBytes(guid: String): ByteArray {
    val hex = guid.replace("-", "")
    require(hex.length == 32 && hex.all { it.isDigit() || it.lowercaseChar() in 'a'..'f' }) { "not a GUID: $guid" }
    val raw = ByteArray(16) { hex.substring(it * 2, it * 2 + 2).toInt(16).toByte() }
    val order = intArrayOf(3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15)
    return ByteArray(16) { raw[order[it]] }
}

/** The dialog options: [current] plus file-system paths only, no working-folder change, and the save or open checks. */
fun dialogOptions(save: Boolean, current: Int): Int = current or ComFlags.FOS_FORCEFILESYSTEM or ComFlags.FOS_NOCHANGEDIR or
    if (save) ComFlags.FOS_OVERWRITEPROMPT else ComFlags.FOS_FILEMUSTEXIST or ComFlags.FOS_PATHMUSTEXIST

/** Thrown for a failed COM call; [hr] is its HRESULT. */
class ComFailure(val call: String, val hr: Int) : Exception("$call failed: 0x%08X".format(hr))

/** [hr] as a result: true for success, false for a cancelled dialog, else a [ComFailure]. */
fun checkHr(call: String, hr: Int, cancelOk: Boolean = false): Boolean = when {
    hr >= 0 -> true
    cancelOk && hr == ComFlags.HR_CANCELLED -> false
    else -> throw ComFailure(call, hr)
}
