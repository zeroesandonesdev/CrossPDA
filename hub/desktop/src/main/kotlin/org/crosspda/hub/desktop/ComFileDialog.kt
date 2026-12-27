package org.crosspda.hub.desktop

import com.sun.jna.Function
import com.sun.jna.Library
import com.sun.jna.Memory
import com.sun.jna.Native
import com.sun.jna.Pointer
import com.sun.jna.WString
import com.sun.jna.ptr.IntByReference
import com.sun.jna.ptr.PointerByReference
import java.awt.Frame

// Windows' Common Item Dialog through JNA core (design D17, task 14.4): COM by
// hand, with the slots and values in ComValues. Loaded only on Windows.

private interface Ole32 : Library {
    fun CoInitializeEx(reserved: Pointer?, coInit: Int): Int
    fun CoUninitialize()
    fun CoCreateInstance(clsid: Pointer, outer: Pointer?, context: Int, iid: Pointer, out: PointerByReference): Int
    fun CoTaskMemFree(p: Pointer?)
}

internal object ComFileDialog {
    /** ole32, loaded once; null after a failed load, so it isn't tried again. */
    private val ole32: Ole32? by lazy { runCatching { Native.load("ole32", Ole32::class.java) }.getOrNull() }

    /** The window handle of [frame], 0 when it has none (then the dialog has no owner). */
    fun windowHandle(frame: Frame?): Long = if (frame == null || !frame.isDisplayable) 0L else Native.getComponentID(frame)

    /** Calls slot [slot] of the COM object [self] with [args]; returns the HRESULT. */
    private fun call(self: Pointer, slot: Int, vararg args: Any?): Int {
        val fn = self.getPointer(0).getPointer(slot.toLong() * Native.POINTER_SIZE)
        return Function.getFunction(fn, Function.ALT_CONVENTION).invokeInt(arrayOf(self, *args))
    }

    private fun release(p: Pointer?) {
        if (p != null) call(p, ComSlots.RELEASE)
    }

    private fun guid(s: String): Memory = Memory(16).apply { write(0, guidBytes(s), 0, 16) }

    private fun wide(s: String): Memory = Memory((s.length + 1L) * 2).apply { setWideString(0, s) }

    /**
     * Shows the dialog for [r], modal to [owner] (0 for none), on the calling
     * thread, which must be free to be a COM apartment. The chosen path, null if
     * cancelled; throws on any failure.
     */
    fun show(r: FileRequest, owner: Long): String? {
        val com = ole32 ?: throw IllegalStateException("ole32 not available")
        val init = com.CoInitializeEx(null, ComFlags.COINIT_APARTMENTTHREADED or ComFlags.COINIT_DISABLE_OLE1DDE)
        checkHr("CoInitializeEx", init)
        try {
            return showIn(com, r, owner)
        } finally {
            // S_OK and S_FALSE both need a matching CoUninitialize.
            com.CoUninitialize()
        }
    }

    private fun showIn(com: Ole32, r: FileRequest, owner: Long): String? {
        val out = PointerByReference()
        val clsid = guid(if (r.save) ComIds.CLSID_FILE_SAVE_DIALOG else ComIds.CLSID_FILE_OPEN_DIALOG)
        val iid = guid(if (r.save) ComIds.IID_IFILE_SAVE_DIALOG else ComIds.IID_IFILE_OPEN_DIALOG)
        checkHr("CoCreateInstance", com.CoCreateInstance(clsid, null, ComFlags.CLSCTX_INPROC_SERVER, iid, out))
        val dialog = out.value ?: throw ComFailure("CoCreateInstance", 0)
        try {
            val options = IntByReference()
            checkHr("GetOptions", call(dialog, ComSlots.GET_OPTIONS, options))
            checkHr("SetOptions", call(dialog, ComSlots.SET_OPTIONS, dialogOptions(r.save, options.value)))
            checkHr("SetTitle", call(dialog, ComSlots.SET_TITLE, WString(r.title)))
            // COMDLG_FILTERSPEC[]: two string pointers per type. The array and strings stay referenced until Show returns.
            val strings = ArrayList<Memory>()
            if (r.types.isNotEmpty()) {
                val specs = Memory(r.types.size * 2L * Native.POINTER_SIZE).also { strings += it }
                r.types.forEachIndexed { i, t ->
                    val name = wide(t.name).also { strings += it }
                    val pattern = wide(t.pattern).also { strings += it }
                    specs.setPointer(i * 2L * Native.POINTER_SIZE, name)
                    specs.setPointer((i * 2L + 1) * Native.POINTER_SIZE, pattern)
                }
                checkHr("SetFileTypes", call(dialog, ComSlots.SET_FILE_TYPES, r.types.size, specs))
                checkHr("SetFileTypeIndex", call(dialog, ComSlots.SET_FILE_TYPE_INDEX, 1))
            }
            r.defaultExtension?.let { checkHr("SetDefaultExtension", call(dialog, ComSlots.SET_DEFAULT_EXTENSION, WString(it))) }
            r.defaultName?.let { checkHr("SetFileName", call(dialog, ComSlots.SET_FILE_NAME, WString(it))) }
            if (!checkHr("Show", call(dialog, ComSlots.SHOW, if (owner == 0L) null else Pointer(owner)), cancelOk = true)) return null
            strings.clear()
            val itemOut = PointerByReference()
            checkHr("GetResult", call(dialog, ComSlots.GET_RESULT, itemOut))
            val item = itemOut.value ?: throw ComFailure("GetResult", 0)
            try {
                val nameOut = PointerByReference()
                checkHr("GetDisplayName", call(item, ComSlots.ITEM_GET_DISPLAY_NAME, ComFlags.SIGDN_FILESYSPATH, nameOut))
                val name = nameOut.value ?: throw ComFailure("GetDisplayName", 0)
                try {
                    return name.getWideString(0)
                } finally {
                    com.CoTaskMemFree(name)
                }
            } finally {
                release(item)
            }
        } finally {
            release(dialog)
        }
    }
}
