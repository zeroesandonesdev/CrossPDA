package org.crosspda.hub.net

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.fixtureJson
import org.crosspda.hub.store.hexToBytes
import org.crosspda.hub.store.sha256
import org.crosspda.hub.store.toHex
import org.crosspda.hub.sync.Frames
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.Msg
import org.crosspda.hub.sync.PROTOCOL_VERSION
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

private fun JsonObject.hex(k: String) = hexToBytes(this[k]!!.jsonPrimitive.content)!!
private fun JsonObject.str(k: String) = this[k]!!.jsonPrimitive.content

// Hub pairing against test/pim_fixtures/sync/pairing.json.
class PairingFixtureTest {
    private val fx = fixtureJson("sync/pairing.json")
    private val dev = fx["device"]!!.jsonObject
    private val hubFx = fx["hub"]!!.jsonObject
    private val devCopy = CopyId.parse(dev.str("copyId"))!!
    private val hubCopy = CopyId.parse(hubFx.str("copyId"))!!

    private class Rig(fx: PairingFixtureTest, val hub: HubSide = HubSide()) {
        val events = ArrayList<PairingEvent>()
        val pairing = HubPairing(hub.peers, fx.hubCopy, fx.hubFx.str("name"), CountingRandom(9), { events += it },
            privateKey = fx.hubFx.hex("privateKey"), nonce = fx.hubFx.hex("nonce"))
        fun rx(m: Msg): List<Msg> = pairing.receive(Frames.decode(Frames.encode(m))).map { Frames.decode(Frames.encode(it)) }
    }

    private fun hello() = Msg.PairHello(PROTOCOL_VERSION, devCopy, dev.str("name"))
    private fun key(pub: ByteArray = dev.hex("publicKey")) = Msg.PairKey(pub, dev.hex("nonce"))

    @Test
    fun cryptoMatchesTheFixture() {
        assertContentEquals(dev.hex("publicKey"), SyncCrypto.x25519Public(dev.hex("privateKey")))
        assertContentEquals(fx.hex("shared"), SyncCrypto.x25519(hubFx.hex("privateKey"), dev.hex("publicKey")))
        val t = HubPairing.transcript(devCopy, hubCopy, dev.str("name").encodeToByteArray(), hubFx.str("name").encodeToByteArray(),
            dev.hex("publicKey"), hubFx.hex("publicKey"), dev.hex("nonce"), hubFx.hex("nonce"))
        assertEquals(fx.str("transcript"), t.toHex())
        assertContentEquals(fx.hex("salt"), sha256(t))
        assertEquals(fx.str("code"), HubPairing.codeOf(t))
        val key = fx.hex("pairingKey")
        assertContentEquals(key, SyncCrypto.hkdf(fx.hex("shared"), fx.hex("salt"), "CrossPDA pairing key".encodeToByteArray(), 32))
        assertContentEquals(fx.hex("pskKey"), SyncCrypto.pskKey(key))
        assertContentEquals(fx.hex("discoveryKey"), SyncCrypto.discoveryKey(key))
        assertContentEquals(fx.hex("confirmKey"), SyncCrypto.confirmKey(key))
        assertEquals(fx.str("pskIdentity"), SyncCrypto.pskIdentity(RecordId(fx.hex("pairingId"))))
        assertEquals(RecordId(fx.hex("pairingId")), pairingIdOf(fx.str("pskIdentity").encodeToByteArray()))
        assertNull(pairingIdOf(fx.str("pskIdentity").uppercase().encodeToByteArray()))
        val z = fx["zeroShared"]!!.jsonObject
        assertNull(SyncCrypto.x25519(hubFx.hex("privateKey"), z.hex("otherPublicKey")))
    }

    @Test
    fun hubPairsAndStoresThePairingBeforeItsConfirm() {
        val r = Rig(this)
        val commit = assertIs<Msg.PairCommit>(r.rx(hello()).single())
        assertEquals(hubCopy, commit.copyId)
        assertEquals("Desktop", commit.name)
        assertContentEquals(fx.hex("commitment"), commit.commitment)
        val reveal = assertIs<Msg.PairReveal>(r.rx(key()).single())
        assertContentEquals(hubFx.hex("publicKey"), reveal.publicKey)
        assertContentEquals(hubFx.hex("nonce"), reveal.nonce)
        assertEquals(PairingEvent.Code(fx.str("code"), "X4 Pro"), r.events.single())
        assertTrue(r.pairing.waitingForUser)
        // The device confirms first; the hub waits for its own user.
        assertEquals(emptyList(), r.rx(Msg.PairConfirm(fx.hex("deviceConfirm"))))
        assertTrue(r.hub.peers.pairings.isEmpty())
        val confirm = assertIs<Msg.PairConfirm>(r.pairing.userConfirm().single())
        assertContentEquals(fx.hex("hubConfirm"), confirm.hmac)
        val p = r.hub.peers.pairings.values.single()
        assertEquals(RecordId(fx.hex("pairingId")), p.id)
        assertContentEquals(fx.hex("pairingKey"), p.key)
        assertEquals(devCopy, p.peerCopyId)
        assertEquals("X4 Pro", p.peerName)
        assertTrue(p.peerVector.entries.isEmpty())
        assertNull(p.lastSession)
        assertTrue(r.pairing.finished)
        assertIs<PairingEvent.Code>(r.events.last(), "Paired only once the confirm is sent")
        r.pairing.confirmSent()
        assertIs<PairingEvent.Paired>(r.events.last())
        r.pairing.confirmSent()
        assertEquals(2, r.events.size)
        // Kept after a reopen.
        r.hub.reopen()
        assertContentEquals(fx.hex("pairingKey"), r.hub.peers.pairings[p.id]!!.key)
    }

    @Test
    fun userConfirmFirstThenDevice() {
        val r = Rig(this)
        r.rx(hello()); r.rx(key())
        assertEquals(emptyList(), r.pairing.userConfirm())
        val confirm = assertIs<Msg.PairConfirm>(r.rx(Msg.PairConfirm(fx.hex("deviceConfirm"))).single())
        assertContentEquals(fx.hex("hubConfirm"), confirm.hmac)
        assertEquals(1, r.hub.peers.pairings.size)
    }

    @Test
    fun cancelReasons() {
        fun cancelled(r: Rig, m: List<Msg>, reason: Int) {
            assertEquals(Msg.PairCancel(reason), m.single())
            assertTrue(r.pairing.finished)
            assertTrue(r.hub.peers.pairings.isEmpty())
            assertEquals(PairingEvent.Cancelled(reason, false), r.events.last())
        }
        // All-zero shared secret.
        Rig(this).let { r -> r.rx(hello()); cancelled(r, r.rx(key(ByteArray(32))), CANCEL_KEY_CHECK) }
        // Wrong device confirm.
        Rig(this).let { r -> r.rx(hello()); r.rx(key()); r.pairing.userConfirm()
            cancelled(r, r.rx(Msg.PairConfirm(ByteArray(32))), CANCEL_CONFIRM_CHECK) }
        // Empty and over-long names, another protocol version.
        Rig(this).let { r -> cancelled(r, r.rx(Msg.PairHello(PROTOCOL_VERSION, devCopy, "")), CANCEL_MALFORMED) }
        Rig(this).let { r -> cancelled(r, r.rx(Msg.PairHello(PROTOCOL_VERSION, devCopy, "x".repeat(65))), CANCEL_MALFORMED) }
        Rig(this).let { r -> cancelled(r, r.rx(Msg.PairHello(2, devCopy, "X4 Pro")), CANCEL_MALFORMED) }
        // Out of order.
        Rig(this).let { r -> cancelled(r, r.rx(key()), CANCEL_MALFORMED) }
        // The hub's user: codes differ, or Cancel.
        Rig(this).let { r -> r.rx(hello()); r.rx(key()); cancelled(r, r.pairing.userCancel(CANCEL_CODES_DIFFER), CANCEL_CODES_DIFFER) }
        Rig(this).let { r -> r.rx(hello()); r.rx(key()); r.rx(Msg.PairConfirm(fx.hex("deviceConfirm")))
            cancelled(r, r.pairing.userCancel(), CANCEL_USER) }
        // The device cancels: nothing sent back, nothing stored.
        Rig(this).let { r -> r.rx(hello()); r.rx(key())
            assertEquals(emptyList(), r.rx(Msg.PairCancel(CANCEL_USER)))
            assertEquals(PairingEvent.Cancelled(CANCEL_USER, true), r.events.last())
            assertEquals(emptyList(), r.pairing.userConfirm())
            assertTrue(r.hub.peers.pairings.isEmpty()) }
    }

    @Test
    fun rePairingReplacesTheDevicesOldPairing() {
        val hub = HubSide()
        val old = RecordId(ByteArray(16) { 1 })
        val other = RecordId(ByteArray(16) { 2 })
        check(hub.peers.putPairing(org.crosspda.hub.store.Pairing(old, ByteArray(32) { 1 }, devCopy, "X4 Pro")))
        check(hub.peers.putPairing(org.crosspda.hub.store.Pairing(other, ByteArray(32) { 2 }, CopyId(77), "X3")))
        val r = Rig(this, hub)
        r.rx(hello()); r.rx(key()); r.rx(Msg.PairConfirm(fx.hex("deviceConfirm")))
        assertIs<Msg.PairConfirm>(r.pairing.userConfirm().single())
        assertEquals(setOf(RecordId(fx.hex("pairingId")), other), hub.peers.pairings.keys)
        hub.reopen()
        assertEquals(setOf(RecordId(fx.hex("pairingId")), other), hub.peers.pairings.keys)
    }

    @Test
    fun rawNameBytesAreKeptAndKeepaliveIgnored() {
        val raw = byteArrayOf(0x58, 0xFF.toByte(), 0x34) // not valid UTF-8
        val r = Rig(this)
        assertEquals(emptyList(), r.rx(Msg.Keepalive))
        r.rx(Msg.PairHello(PROTOCOL_VERSION, devCopy, raw))
        r.rx(key())
        val t = HubPairing.transcript(devCopy, hubCopy, raw, "Desktop".encodeToByteArray(),
            dev.hex("publicKey"), hubFx.hex("publicKey"), dev.hex("nonce"), hubFx.hex("nonce"))
        assertEquals(HubPairing.codeOf(t), r.pairing.code)
    }

    @Test
    fun pairingWriteFailureCancels() {
        val r = Rig(this)
        r.rx(hello()); r.rx(key()); r.rx(Msg.PairConfirm(fx.hex("deviceConfirm")))
        r.hub.files.fail = true
        assertEquals(Msg.PairCancel(CANCEL_USER), r.pairing.userConfirm().single())
    }

    @Test
    fun discoveryReplyMatchesTheFixture() {
        val hub = HubSide()
        val d = fx["discovery"]!!.jsonObject
        val server = HubServer(hub.sync, "Desktop", CountingRandom(3))
        assertNull(server.discoveryReply(d.hex("request")), "no pairings: kind 1 ignored")
        hub.peers.putPairing(org.crosspda.hub.store.Pairing(RecordId(fx.hex("pairingId")), fx.hex("pairingKey"), devCopy, "X4 Pro"))
        server.refreshKeys()
        assertEquals(d.str("reply"), server.discoveryReply(d.hex("request"))!!.toHex())
        val kind2 = d.hex("request").also { it[4] = 2 }
        assertNull(server.discoveryReply(kind2), "kind 2 only while pairing is open")
        val other = d.hex("request").also { it[5] = 2 }
        assertNull(server.discoveryReply(other))
        assertNull(server.discoveryReply(d.hex("request").copyOf(21)))
    }

    @Test
    fun pairingFramesRoundTrip() {
        val msgs = listOf(hello(), Msg.PairCommit(1, hubCopy, "Desktop", ByteArray(32) { it.toByte() }), Msg.PairCancel(5))
        for (m in msgs) assertEquals(m, Frames.decode(Frames.encode(m)))
        // PairKey: type 0x22, 4 + 1 + 48 bytes.
        val k = Frames.encode(key())
        assertEquals(53, k.size)
        assertEquals(0x22, k[4].toInt())
    }
}
