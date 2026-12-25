package org.crosspda.hub.sync

import org.crosspda.hub.store.PimStore
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Design D13: the desktop adopts the device's Inbox on a pairing's first session. */
class InboxAdoptionTest {
    private fun assertEqualStores(hub: HubSide, dev: FakeDevice) = assertEquals(syncedState(hub.store), syncedState(dev.store))

    @Test
    fun theDesktopAdoptsTheDevicesInboxAndArea1OnTheFirstSession() {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        assertTrue(hub.store.ensureDefaultNotebook("Inbox"))
        val hubInbox = hub.store.defaultNotebook()
        val child = hub.store.createNotebook("Desk", hubInbox)!!
        val n = note("Typed on the desktop")
        assertTrue(hub.store.createItem(n))
        assertTrue(hub.store.trashItem(n.id))
        val kept = note("Also on the desktop")
        assertTrue(hub.store.createItem(kept))
        assertTrue(hub.store.setCustomLabel(1, "Desk label"))
        hub.clock.now += 60_000 // the hub's area 1 is newer, yet the device's wins on this session
        assertTrue(hub.store.setCustomLabel(3, "Only on the desktop"))
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        val devInbox = dev.store.defaultNotebook()
        assertTrue(dev.store.setCustomLabel(2, "Car"))
        assertTrue(hubInbox != devInbox)

        val r = runSession(hub, dev)
        assertEquals(true, r.hub?.ok, "${r.hub} ${dev.abort}")
        assertEqualStores(hub, dev)
        for (s in listOf(hub.store, dev.store)) {
            assertEquals(devInbox, s.defaultNotebook())
            assertNull(s.notebook(hubInbox))
            assertEquals(devInbox, s.item(kept.id)!!.notebook)
            assertEquals(devInbox, s.item(n.id)!!.notebook) // trashed items move too
            assertEquals(devInbox, s.notebook(child)!!.parent)
            assertEquals("Car", s.customLabel(2))
            assertEquals("", s.customLabel(1)) // the device's area 1 wins for the whole area
            assertEquals("", s.customLabel(3))
        }
        // Later sessions merge area 1 normally.
        hub.clock.now += 1_000
        assertTrue(hub.store.setCustomLabel(1, "Shoe size"))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertEquals("Shoe size", dev.store.customLabel(1))
        assertEquals("Car", dev.store.customLabel(2))
        assertEqualStores(hub, dev)
    }

    @Test
    fun aRepairingThatAlreadySharesTheInboxDeletesNothing() {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev, 0xA0)
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        val inbox = dev.store.defaultNotebook()
        assertEquals(inbox, hub.store.defaultNotebook())
        assertTrue(hub.store.setCustomLabel(1, "Kept"))
        // The pairing is removed and made again: a new first session.
        assertTrue(hub.peers.removePairing(dev.pairingId))
        pair(hub, dev, 0x10)
        assertEquals(true, runSession(hub, dev).hub?.ok)
        for (s in listOf<PimStore>(hub.store, dev.store)) {
            assertEquals(inbox, s.defaultNotebook())
            assertTrue(s.notebook(inbox) != null)
            assertEquals("Kept", s.customLabel(1))
        }
        assertEqualStores(hub, dev)
    }

    @Test
    fun aHubWithoutAnInboxTakesTheDevicesAsItIs() {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertEquals(dev.store.defaultNotebook(), hub.store.defaultNotebook())
        assertEqualStores(hub, dev)
    }
}
