package org.crosspda.hub.net

import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.SystemWallClock
import org.crosspda.hub.store.Item
import org.crosspda.hub.sync.HubSync
import java.io.File
import java.time.LocalDate

/**
 * Test only: a hub with no window, for checking the emulator's device sync
 * against a real hub (`./gradlew :shared:headlessHub -PhubDir=<folder>`).
 * Pairing stays open and every code is confirmed without asking, so it must
 * never be the shipped app. On an empty store it adds one note, so the
 * device has something to receive. It prints each event and, after each
 * session, the store's item titles; it runs until killed.
 */
fun main(args: Array<String>) {
    val folder = File(args.firstOrNull() ?: error("usage: HeadlessHub <store folder>"))
    check(folder.isDirectory || folder.mkdirs()) { "Can't create $folder" }
    val store = PimStore(JvmFiles(), SystemWallClock, SecureRandomSource, folder.path)
    check(store.open().log.status != Log.OpenStatus.Failed) { "Can't open the store in $folder" }
    val peers = SyncFile(JvmFiles(), folder.path, store.clock) { store.copyId }
    check(peers.open()) { "Can't open the sync file in $folder" }
    if (store.itemCount() == 0) {
        check(store.ensureDefaultNotebook("Inbox"))
        check(store.createItem(Item(title = "Typed on the hub", body = "From the headless test hub", roles = Role.NOTE)))
    }
    val sync = HubSync(store, peers) { LocalDate.now().let { it.year * 10000 + it.monthValue * 100 + it.dayOfMonth } }
    lateinit var server: HubServer
    fun titles(): String = synchronized(server.storeLock) {
        val list = ArrayList<String>()
        store.forEachItem(PimStore.Hidden.Include) { list.add(it.title) }
        list.sorted().joinToString(" | ")
    }
    server = HubServer(sync, "Headless hub", SecureRandomSource, onEvent = { e ->
        println("HUB $e")
        when (e) {
            // confirmPairing blocks on the network: not on the connection's own thread.
            is HubEvent.PairingStep -> if (e.event is PairingEvent.Code) Thread { server.confirmPairing() }.start()
            is HubEvent.SessionDone -> println("HUB items (${store.itemCount()}): ${titles()}")
            else -> Unit
        }
        System.out.flush()
    })
    // Sync automatically, as the desktop app: a file named "auto-off" in the
    // store folder turns it off.
    val autoGo = AutoSyncGo({ !File(folder, "auto-off").exists() }) {
        println("HUB automatic Go sent to ${server.syncNow(start = SessionStart.Automatic)} device(s)")
        System.out.flush()
    }
    sync.onLocalChange = { autoGo.changed() }
    server.start()
    server.openPairing()
    println("HUB ready in $folder; items (${store.itemCount()}): ${titles()}")
    System.out.flush()
    // Sync now: create a file named "go" in the store folder; it is deleted when Go is sent.
    // A file named "edit" adds a note first, so the device has a change to receive.
    val go = File(folder, "go")
    val edit = File(folder, "edit")
    var edits = 0
    while (true) {
        Thread.sleep(500)
        if (edit.delete()) {
            edits++
            synchronized(server.storeLock) {
                sync.edit { store.createItem(Item(title = "Hub edit $edits", body = "", roles = Role.NOTE)) }
            }
            println("HUB edit $edits added")
        }
        if (go.delete()) println("HUB Go sent to ${server.syncNow()} device(s)")
        System.out.flush()
    }
}
