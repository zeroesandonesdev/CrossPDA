package org.crosspda.hub.desktop.ui.skin.windows

import com.sun.jna.Library
import com.sun.jna.Native
import com.sun.jna.Pointer
import com.sun.jna.WString
import com.sun.jna.ptr.IntByReference

// The registry reads behind SystemLook (design D17), through JNA's core jar
// only: one function of advapi32, bound here. Loaded only on Windows.

/** advapi32's `RegGetValueW`, the one registry call needed. */
private interface Advapi32 : Library {
    @Suppress("FunctionName")
    fun RegGetValueW(key: Pointer, subKey: WString, value: WString, flags: Int, type: IntByReference?, data: ByteArray?, size: IntByReference): Int
}

internal object WindowsReader {
    /** `HKEY_CURRENT_USER`: (HKEY)(LONG)0x80000001, sign-extended on 64-bit. */
    // toLong() sign-extends explicitly, rather than relying on createConstant(Int).
    private val HKCU: Pointer = Pointer.createConstant(0x80000001.toInt().toLong())
    private const val RRF_RT_REG_BINARY = 0x08
    private const val RRF_RT_REG_DWORD = 0x10
    private const val ERROR_SUCCESS = 0
    /** Room for the 32-byte palette with some to spare. */
    private const val BUFFER = 64

    /** advapi32, loaded once; null after a failed load, so it isn't tried at every activation. */
    private val api: Advapi32? by lazy { runCatching { Native.load("advapi32", Advapi32::class.java) }.getOrNull() }

    private fun bytes(subKey: String, value: String, flags: Int): ByteArray? {
        val data = ByteArray(BUFFER)
        val size = IntByReference(BUFFER)
        val rc = (api ?: return null).RegGetValueW(HKCU, WString(subKey), WString(value), flags, null, data, size)
        return if (rc == ERROR_SUCCESS) data.copyOf(size.value.coerceIn(0, BUFFER)) else null
    }

    private fun dword(subKey: String, value: String): Int? = bytes(subKey, value, RRF_RT_REG_DWORD)?.takeIf { it.size >= 4 }?.let {
        (it[0].toInt() and 0xFF) or ((it[1].toInt() and 0xFF) shl 8) or ((it[2].toInt() and 0xFF) shl 16) or ((it[3].toInt() and 0xFF) shl 24)
    }

    fun read(): RegistryValues = RegistryValues(
        accentPalette = bytes("Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent", "AccentPalette", RRF_RT_REG_BINARY),
        accentColor = dword("Software\\Microsoft\\Windows\\DWM", "AccentColor"),
        appsUseLightTheme = dword("Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", "AppsUseLightTheme"),
    )
}
