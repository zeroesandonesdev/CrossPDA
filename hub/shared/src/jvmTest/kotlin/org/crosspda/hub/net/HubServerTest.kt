package org.crosspda.hub.net

import org.bouncycastle.tls.BasicTlsPSKIdentity
import org.bouncycastle.tls.ExtensionType
import org.bouncycastle.tls.PSKTlsClient
import org.bouncycastle.tls.ProtocolVersion
import org.bouncycastle.tls.TlsClientProtocol
import org.bouncycastle.tls.crypto.impl.bc.BcTlsCrypto
import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.sha256
import org.crosspda.hub.sync.ABORT_CANCELLED
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.FrameReader
import org.crosspda.hub.sync.Frames
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.Msg
import org.crosspda.hub.sync.PROTOCOL_VERSION
import org.crosspda.hub.sync.note
import org.crosspda.hub.sync.pair
import org.crosspda.hub.sync.syncedState
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.Socket
import java.net.SocketTimeoutException
import java.security.SecureRandom
import java.util.Hashtable
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertIs
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue
import kotlin.concurrent.thread

// The hub's listeners over localhost: TLS-PSK sessions, refusals, discovery
// and pairing. Ports are picked by the OS.
class HubServerTest {
    private val loopback = InetAddress.getLoopbackAddress()
    private val hub = HubSide()
    private val events = LinkedBlockingQueue<HubEvent>()
    private val server = HubServer(hub.sync, "Desktop", CountingRandom(7), HubPorts(0, 0, 0), loopback) { events += it }

    @AfterTest
    fun stop() = server.stop()

    private inline fun <reified T : HubEvent> next(): T {
        while (true) {
            val e = events.poll(10, TimeUnit.SECONDS) ?: error("no ${T::class.simpleName}")
            if (e is T) return e
        }
    }

    private class Client(identity: String, psk: ByteArray, private val etm: Boolean = true) :
        PSKTlsClient(BcTlsCrypto(SecureRandom()), BasicTlsPSKIdentity(identity, psk)) {
        override fun getSupportedVersions(): Array<ProtocolVersion> = ProtocolVersion.TLSv12.only()
        override fun getSupportedCipherSuites() = intArrayOf(SUITE)
        override fun getClientExtensions(): Hashtable<*, *> {
            @Suppress("UNCHECKED_CAST")
            val ext = (super.getClientExtensions() ?: Hashtable<Int, ByteArray>()) as Hashtable<Int, ByteArray>
            if (etm) ext[ExtensionType.encrypt_then_mac] = ByteArray(0) else ext.remove(ExtensionType.encrypt_then_mac)
            return ext
        }
    }

    private fun connect(identity: String, psk: ByteArray, etm: Boolean = true): Pair<Socket, TlsClientProtocol> {
        val s = Socket(loopback, server.sessionPort)
        s.soTimeout = 10_000
        val p = TlsClientProtocol(s.getInputStream(), s.getOutputStream())
        p.connect(Client(identity, psk, etm))
        return s to p
    }

    private fun send(out: OutputStream, msgs: List<Msg>) {
        for (m in msgs) out.write(Frames.encode(m))
        out.flush()
    }

    /** Runs the fake device over a connected stream until it finishes. */
    private fun drive(dev: FakeDevice, input: InputStream, out: OutputStream) {
        send(out, dev.start())
        val reader = FrameReader()
        val buf = ByteArray(4096)
        while (!dev.finished) {
            val n = input.read(buf)
            if (n < 0) break
            for (f in reader.feed(buf.copyOf(n))) {
                val m = Frames.decode(f)
                if (m is Msg.Keepalive) continue
                send(out, dev.receive(m))
            }
        }
    }

    @Test
    fun sessionOverTlsPsk() {
        val dev = FakeDevice()
        pair(hub, dev)
        check(hub.store.createItem(note("From the desktop")))
        check(dev.store.createItem(note("From the device")))
        server.start()
        next<HubEvent.Listening>()
        val key = hub.peers.pairings[dev.pairingId]!!.key
        val (s, p) = connect(SyncCrypto.pskIdentity(dev.pairingId), SyncCrypto.pskKey(key))
        drive(dev, p.inputStream, p.outputStream)
        p.close(); s.close()
        val r = next<HubEvent.SessionDone>().result
        assertTrue(r.ok, "$r")
        assertEquals(1, r.merged)
        assertEquals(syncedState(hub.store), syncedState(dev.store))
    }

    @Test
    fun unpairedCopiesAreRefused() {
        val dev = FakeDevice()
        pair(hub, dev)
        server.start()
        val key = hub.peers.pairings[dev.pairingId]!!.key
        // An identity the hub doesn't hold.
        val unknown = RecordId(ByteArray(16) { 7 })
        assertFailsWith<IOException> { connect(SyncCrypto.pskIdentity(unknown), SyncCrypto.pskKey(key)) }
        next<HubEvent.ConnectionRefused>()
        // A held identity with the wrong key (a copy that never paired).
        assertFailsWith<IOException> { connect(SyncCrypto.pskIdentity(dev.pairingId), ByteArray(32) { 1 }) }
        next<HubEvent.ConnectionRefused>()
        // Upper-case hex is not the identity.
        assertFailsWith<IOException> { connect(SyncCrypto.pskIdentity(dev.pairingId).uppercase(), SyncCrypto.pskKey(key)) }
        next<HubEvent.ConnectionRefused>()
        // Encrypt-then-MAC is required.
        assertFailsWith<IOException> { connect(SyncCrypto.pskIdentity(dev.pairingId), SyncCrypto.pskKey(key), etm = false) }
        next<HubEvent.ConnectionRefused>()
        assertNull(hub.peers.pairings[dev.pairingId]!!.lastSession)
    }

    @Test
    fun aRemovedPairingIsRefused() {
        val dev = FakeDevice()
        pair(hub, dev)
        val key = hub.peers.pairings[dev.pairingId]!!.key
        check(hub.peers.removePairing(dev.pairingId))
        server.start()
        assertFailsWith<IOException> { connect(SyncCrypto.pskIdentity(dev.pairingId), SyncCrypto.pskKey(key)) }
        next<HubEvent.ConnectionRefused>()
    }

    private fun udp(req: ByteArray): ByteArray? = DatagramSocket(0, loopback).use { ds ->
        ds.soTimeout = 1000
        ds.send(DatagramPacket(req, req.size, loopback, server.discoveryPort))
        val buf = ByteArray(512)
        val p = DatagramPacket(buf, buf.size)
        try { ds.receive(p); buf.copyOf(p.length) } catch (_: SocketTimeoutException) { null }
    }

    private fun request(kind: Int, nonce: ByteArray) = "CPDS".encodeToByteArray() + byteArrayOf(kind.toByte(), 1) + nonce

    @Test
    fun pairOverTheNetworkThenDiscoverAndSync() {
        server.start()
        val nonce = ByteArray(16) { it.toByte() }
        assertNull(udp(request(2, nonce)), "kind 2 only while pairing is open")
        assertNull(udp(request(1, nonce)), "kind 1 ignored with no pairings")
        server.openPairing()
        val port = next<HubEvent.PairingOpen>().port
        val r2 = assertNotNull(udp(request(2, nonce)))
        assertEquals("CPDS", r2.copyOf(4).decodeToString())
        assertEquals(port, (r2[6].toInt() and 0xFF) or ((r2[7].toInt() and 0xFF) shl 8))
        assertEquals("Desktop", r2.copyOfRange(9, 9 + r2[8]).decodeToString())

        // The device's side of pairing, written out here.
        val dev = FakeDevice()
        val s = Socket(loopback, port).apply { soTimeout = 10_000 }
        val input = s.getInputStream()
        val out = s.getOutputStream()
        val reader = FrameReader()
        val pending = ArrayDeque<Msg>()
        fun read(): Msg {
            val buf = ByteArray(1024)
            while (pending.isEmpty()) {
                val n = input.read(buf)
                check(n > 0)
                pending += reader.feed(buf.copyOf(n)).map { Frames.decode(it) }
            }
            return pending.removeFirst()
        }
        send(out, listOf(Msg.PairHello(PROTOCOL_VERSION, dev.store.copyId, "X4 Pro")))
        val commit = assertIs<Msg.PairCommit>(read())
        val priv = ByteArray(32) { (it * 5 + 1).toByte() }
        val pub = SyncCrypto.x25519Public(priv)
        val devNonce = ByteArray(16) { 9 }
        send(out, listOf(Msg.PairKey(pub, devNonce)))
        val reveal = assertIs<Msg.PairReveal>(read())
        assertContentEquals(commit.commitment, sha256(reveal.publicKey, reveal.nonce))
        val t = HubPairing.transcript(dev.store.copyId, commit.copyId, "X4 Pro".encodeToByteArray(), commit.name.encodeToByteArray(), pub, reveal.publicKey, devNonce, reveal.nonce)
        val code = assertIs<PairingEvent.Code>(next<HubEvent.PairingStep>().event)
        assertEquals(HubPairing.codeOf(t), code.code)
        val shared = SyncCrypto.x25519(priv, reveal.publicKey)!!
        val salt = sha256(t)
        val key = SyncCrypto.hkdf(shared, salt, "CrossPDA pairing key".encodeToByteArray(), 32)
        val id = RecordId(SyncCrypto.hkdf(shared, salt, "CrossPDA pairing id".encodeToByteArray(), 16))
        val ck = SyncCrypto.confirmKey(key)
        send(out, listOf(Msg.PairConfirm(SyncCrypto.hmac(ck, "CrossPDA device confirm".encodeToByteArray(), salt))))
        server.confirmPairing()
        val hubConfirm = assertIs<Msg.PairConfirm>(read())
        assertContentEquals(SyncCrypto.hmac(ck, "CrossPDA hub confirm".encodeToByteArray(), salt), hubConfirm.hmac)
        assertIs<PairingEvent.Paired>(next<HubEvent.PairingStep>().event)
        s.close()
        assertContentEquals(key, hub.peers.pairings[id]!!.key)

        // Discovery now answers kind 1 with this pairing's tag.
        val r1 = assertNotNull(udp(request(1, nonce)))
        assertEquals(server.sessionPort, (r1[6].toInt() and 0xFF) or ((r1[7].toInt() and 0xFF) shl 8))
        assertEquals(1, r1[8].toInt())
        val tag = SyncCrypto.hmac(SyncCrypto.discoveryKey(key), "CrossPDA discover".encodeToByteArray(), nonce).copyOf(8)
        assertContentEquals(tag, r1.copyOfRange(9, 17))
        server.closePairing()
        assertNull(udp(request(2, nonce)))

        // And the new pairing syncs.
        check(dev.peers.putPairing(org.crosspda.hub.store.Pairing(id, key, hub.store.copyId, "Desktop")))
        dev.pairingId = id
        val (ts, p) = connect(SyncCrypto.pskIdentity(id), SyncCrypto.pskKey(key))
        drive(dev, p.inputStream, p.outputStream)
        p.close(); ts.close()
        assertTrue(next<HubEvent.SessionDone>().result.ok)
    }

    private fun readAll(s: Socket, max: Int = PAIR_FRAME_MAX): List<Msg> {
        val reader = FrameReader(max)
        val got = ArrayList<Msg>()
        val buf = ByteArray(1024)
        while (true) {
            val n = try { s.getInputStream().read(buf) } catch (_: IOException) { -1 }
            if (n < 0) break
            got += reader.feed(buf, n).map { Frames.decode(it) }
        }
        return got
    }

    /** A device that refuses its first store step sends Abort 7 instead of Hello: the session ends, nothing changes. */
    @Test
    fun abort7BeforeHelloEndsTheSessionQuietly() {
        val dev = FakeDevice()
        pair(hub, dev)
        server.start()
        val before = syncedState(hub.store)
        val key = hub.peers.pairings[dev.pairingId]!!.key
        val (s, p) = connect(SyncCrypto.pskIdentity(dev.pairingId), SyncCrypto.pskKey(key))
        p.outputStream.write(Frames.encode(Msg.Abort(ABORT_CANCELLED, "store refused")))
        p.outputStream.flush()
        val r = next<HubEvent.SessionDone>().result
        assertEquals(ABORT_CANCELLED, r.abort)
        assertTrue(!r.ok)
        val reader = FrameReader()
        val buf = ByteArray(1024)
        val got = ArrayList<Msg>()
        while (true) {
            val n = try { p.inputStream.read(buf) } catch (_: IOException) { -1 }
            if (n < 0) break
            got += reader.feed(buf, n).map { Frames.decode(it) }
        }
        s.close()
        assertEquals(emptyList(), got, "no answer to an Abort")
        assertEquals(before, syncedState(hub.store))
    }

    @Test
    fun aBadFrameLengthEndsTheSessionWithAbort8() {
        val dev = FakeDevice()
        pair(hub, dev)
        server.start()
        val key = hub.peers.pairings[dev.pairingId]!!.key
        val (s, p) = connect(SyncCrypto.pskIdentity(dev.pairingId), SyncCrypto.pskKey(key))
        p.outputStream.write(byteArrayOf(2, 0, 0, 0, 1)) // length 2 < 5
        p.outputStream.flush()
        val reader = FrameReader()
        val buf = ByteArray(1024)
        val got = ArrayList<Msg>()
        while (true) {
            val n = try { p.inputStream.read(buf) } catch (_: IOException) { -1 }
            if (n < 0) break
            got += reader.feed(buf, n).map { Frames.decode(it) }
        }
        s.close()
        assertEquals(8, assertIs<Msg.Abort>(got.single()).code)
        val r = next<HubEvent.SessionDone>().result
        assertEquals(8, r.abort)
        assertTrue(!r.ok)
    }

    @Test
    fun connectionsAreCappedAndSlowClientsDropped() {
        server.handshakeTimeoutMs = 800
        server.start()
        val idle = (1..MAX_CONNECTIONS).map { Socket(loopback, server.sessionPort) }
        Thread.sleep(200)
        val extra = Socket(loopback, server.sessionPort).apply { soTimeout = 5_000 }
        assertEquals(-1, extra.getInputStream().read(), "over the cap: closed at once")
        // The idle handshakes are closed by the total deadline even while bytes trickle in.
        val trickle = idle.first()
        val start = System.currentTimeMillis()
        trickle.soTimeout = 5_000
        val ended = thread {
            try {
                // A record header promising 16 KB, then one byte at a time: each byte resets a socket timeout.
                trickle.getOutputStream().write(byteArrayOf(0x16, 3, 3, 0x40, 0))
                while (true) { trickle.getOutputStream().write(0); Thread.sleep(100) }
            } catch (_: Exception) {}
        }
        assertEquals(-1, runCatching { trickle.getInputStream().read() }.getOrDefault(-1))
        val took = System.currentTimeMillis() - start
        assertTrue(took in 500..3_000, "closed after $took ms")
        ended.join(3_000)
        idle.forEach { it.close() }
        // Slots come back: a new connection is served (its read waits instead of ending).
        Thread.sleep(1_200)
        val again = Socket(loopback, server.sessionPort).apply { soTimeout = 300 }
        assertFailsWith<SocketTimeoutException> { again.getInputStream().read() }
        again.close()
    }

    @Test
    fun pairingStepsHaveATotalDeadline() {
        server.pairMessageTimeoutMs = 600
        server.start()
        server.openPairing()
        val port = next<HubEvent.PairingOpen>().port
        val s = Socket(loopback, port).apply { soTimeout = 5_000 }
        val hello = Frames.encode(Msg.PairHello(PROTOCOL_VERSION, FakeDevice().store.copyId, "X4 Pro"))
        val start = System.currentTimeMillis()
        val writer = thread {
            try { for (b in hello) { s.getOutputStream().write(b.toInt()); Thread.sleep(150) } } catch (_: Exception) {}
        }
        val got = readAll(s)
        assertEquals(Msg.PairCancel(CANCEL_TIMEOUT), got.single())
        assertTrue(System.currentTimeMillis() - start < 2_000)
        writer.join(5_000)
        // An over-long pairing frame: PairCancel 6.
        val s2 = Socket(loopback, port).apply { soTimeout = 5_000 }
        s2.getOutputStream().write(byteArrayOf(1, 2, 0, 0, 0x20)) // 513 bytes long
        assertEquals(Msg.PairCancel(CANCEL_MALFORMED), readAll(s2).single())
    }

    @Test
    fun pairingCancelledByTheHubUser() {
        server.start()
        server.openPairing()
        val port = next<HubEvent.PairingOpen>().port
        val s = Socket(loopback, port).apply { soTimeout = 10_000 }
        send(s.getOutputStream(), listOf(Msg.PairHello(PROTOCOL_VERSION, FakeDevice().store.copyId, "X4 Pro"),
            Msg.PairKey(SyncCrypto.x25519Public(ByteArray(32) { 3 }), ByteArray(16))))
        assertIs<PairingEvent.Code>(next<HubEvent.PairingStep>().event)
        server.cancelPairing(CANCEL_CODES_DIFFER)
        val got = readAll(s)
        assertEquals(Msg.PairCancel(CANCEL_CODES_DIFFER), got.last())
        assertTrue(hub.peers.pairings.isEmpty())
    }

    @Test
    fun aPairConfirmThatCantBeSentIsReported() {
        server.start()
        server.openPairing()
        val port = next<HubEvent.PairingOpen>().port
        // The hub's last write fails, as when the device drops just before it.
        server.beforePairConfirm = { it.close() }
        val dev = FakeDevice()
        val device = DevicePairing(port, dev)
        val code = assertIs<PairingEvent.Code>(next<HubEvent.PairingStep>().event)
        assertEquals(device.code.get(10, TimeUnit.SECONDS), code.code)
        server.confirmPairing()
        val end = assertIs<PairingEvent.Unconfirmed>(next<HubEvent.PairingStep>().event)
        assertEquals("X4 Pro", end.deviceName)
        assertEquals(DevicePairingEnd.Lost, device.end.get(10, TimeUnit.SECONDS))
        // Kept (a re-pair replaces it); the device has none.
        assertEquals(setOf(end.pairingId), hub.peers.pairings.keys)
        assertTrue(dev.peers.pairings.isEmpty())
        // Nothing left to cancel: the window falls back to stopping pairing.
        assertEquals(false, server.cancelPairing())
        // No second end is reported.
        assertNull(events.poll(500, TimeUnit.MILLISECONDS)?.takeIf { it is HubEvent.PairingStep })

        // Pairing again replaces the half-made pairing.
        server.beforePairConfirm = {}
        val again = DevicePairing(port, dev)
        assertIs<PairingEvent.Code>(next<HubEvent.PairingStep>().event)
        again.code.get(10, TimeUnit.SECONDS)
        server.confirmPairing()
        val paired = assertIs<PairingEvent.Paired>(next<HubEvent.PairingStep>().event)
        assertEquals(DevicePairingEnd.Paired, again.end.get(10, TimeUnit.SECONDS))
        assertEquals(setOf(paired.pairingId), hub.peers.pairings.keys)
    }
}
