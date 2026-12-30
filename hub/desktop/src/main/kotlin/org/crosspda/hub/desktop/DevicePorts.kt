package org.crosspda.hub.desktop

import java.io.File
import java.io.IOException
import java.util.Base64
import java.util.concurrent.CompletableFuture
import java.util.concurrent.TimeUnit

// hub-firmware-update task 3.1 (design D5): the serial ports of plugged-in
// X4 Pros, found by the ESP32-S3's USB-Serial/JTAG ID, 303A:1001.

const val ESPRESSIF_VID = 0x303A
const val USB_SERIAL_JTAG_PID = 0x1001

/**
 * The ports of plugged-in X4 Pros, sorted: "COM5" on Windows, "/dev/ttyACM0"
 * on Linux; empty elsewhere or when they can't be listed. Blocks (on
 * Windows it runs PowerShell, about a second): call off the UI thread.
 */
fun findDevicePorts(osName: String = System.getProperty("os.name").orEmpty()): List<String> = when {
    osName.startsWith("Windows") -> windowsDevicePorts()
    osName.startsWith("Linux") -> linuxDevicePorts()
    else -> emptyList()
}

/**
 * Linux: each tty in [sysClassTty] whose USB device (the parent of its
 * interface) has the ID, as "/dev/<name>".
 */
fun linuxDevicePorts(sysClassTty: File = File("/sys/class/tty"), dev: String = "/dev"): List<String> =
    sysClassTty.listFiles().orEmpty().filter { tty ->
        val device = File(tty, "device")
        if (!device.exists()) return@filter false
        val usb = runCatching { device.canonicalFile.parentFile }.getOrNull() ?: return@filter false
        hexId(File(usb, "idVendor")) == ESPRESSIF_VID && hexId(File(usb, "idProduct")) == USB_SERIAL_JTAG_PID
    }.map { "$dev/${it.name}" }.sorted()

private fun hexId(f: File): Int? = runCatching { f.readText().trim().toInt(16) }.getOrNull()

/**
 * The Windows query: present devices of the Ports class (Win32_PnPEntity
 * lists present devices only), as "<PNPDeviceID>|<Name>" lines. Progress
 * records are turned off, or PowerShell writes them to piped output.
 */
internal const val WINDOWS_PORTS_SCRIPT =
    "\$ProgressPreference = 'SilentlyContinue'; " +
        "Get-CimInstance -ClassName Win32_PnPEntity -Filter \"ClassGuid='{4d36e978-e325-11ce-bfc1-08002be10318}'\" | " +
        "ForEach-Object { \$_.PNPDeviceID + '|' + \$_.Name }"

/**
 * The PowerShell command line. The script goes base64-encoded (UTF-16LE), as
 * -EncodedCommand takes it: Java doesn't escape the quotes inside an
 * argument on Windows, so a plain -Command would reach PowerShell mangled.
 */
internal val WINDOWS_PORTS_QUERY = listOf(
    "powershell.exe", "-NoProfile", "-NonInteractive", "-EncodedCommand",
    Base64.getEncoder().encodeToString(WINDOWS_PORTS_SCRIPT.toByteArray(Charsets.UTF_16LE)),
)

private val COM_NAME = Regex("""\((COM\d+)\)""")

/** The X4 Pro ports in [WINDOWS_PORTS_QUERY]'s output, such as "USB\VID_303A&PID_1001&MI_00\...|USB Serial Device (COM5)". */
fun parseWindowsPorts(output: String): List<String> = output.lineSequence().mapNotNull { line ->
    val id = line.substringBefore('|').uppercase()
    val name = line.substringAfter('|', "")
    if (!id.startsWith("USB\\VID_303A&PID_1001")) null else COM_NAME.find(name)?.groupValues?.get(1)
}.distinct().sortedBy { it.removePrefix("COM").toIntOrNull() ?: Int.MAX_VALUE }.toList()

private fun windowsDevicePorts(): List<String> {
    val p = try {
        ProcessBuilder(WINDOWS_PORTS_QUERY).redirectErrorStream(true).start()
    } catch (e: IOException) {
        return emptyList()
    }
    p.outputStream.close() // PowerShell can wait on an open input
    val text = CompletableFuture.supplyAsync { runCatching { p.inputStream.bufferedReader().use { it.readText() } }.getOrDefault("") }
    if (!p.waitFor(10, TimeUnit.SECONDS)) {
        p.destroyForcibly()
        return emptyList()
    }
    if (p.exitValue() != 0) return emptyList()
    return parseWindowsPorts(text.get(5, TimeUnit.SECONDS))
}
