package org.crosspda.hub.net

import org.bouncycastle.tls.BasicTlsPSKIdentity
import org.bouncycastle.tls.ExtensionType
import org.bouncycastle.tls.PSKTlsClient
import org.bouncycastle.tls.ProtocolVersion
import org.bouncycastle.tls.TlsClientProtocol
import org.bouncycastle.tls.crypto.impl.bc.BcTlsCrypto
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.sha256
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.FrameReader
import org.crosspda.hub.sync.Frames
import org.crosspda.hub.sync.Msg
import org.crosspda.hub.sync.PROTOCOL_VERSION
import java.io.InputStream
import java.io.OutputStream
import java.net.InetAddress
import java.net.Socket
import java.security.SecureRandom
import java.util.Hashtable
import java.util.concurrent.CompletableFuture
import kotlin.concurrent.thread

// The device's side of pairing and of a TLS session over localhost, for tests
// outside this module (the desktop Sync page). No BouncyCastle types in the API.

private fun send(out: OutputStream, msgs: List<Msg>) {
    for (m in msgs) out.write(Frames.encode(m))
    out.flush()
}

private class MsgReader(private val input: InputStream, max: Int) {
    private val reader = FrameReader(max)
    private val pending = ArrayDeque<Msg>()

    fun next(): Msg? {
        val buf = ByteArray(4096)
        while (pending.isEmpty()) {
            val n = input.read(buf)
            if (n < 0) return null
            pending += reader.feed(buf.copyOf(n)).map { Frames.decode(it) }
        }
        return pending.removeFirst()
    }
}

/** How a device-side pairing ended. */
sealed class DevicePairingEnd {
    object Paired : DevicePairingEnd()
    data class Cancelled(val reason: Int) : DevicePairingEnd()
    object Lost : DevicePairingEnd()
}

/**
 * Runs the device's half of pairing against the hub's pairing [port] on its
 * own thread: Hello, Key, then its Confirm, and waits for the hub user. [code]
 * completes with the 6 digits the device would show; [end] with the outcome.
 * On success the pairing is stored in [dev]'s sync file and [FakeDevice.pairingId] set.
 * [beforeConfirm] runs before the device's Confirm goes out; [dropAfterConfirm]
 * closes the connection right after it (the device switched off or left Wi-Fi).
 */
class DevicePairing(
    port: Int,
    private val dev: FakeDevice,
    private val name: String = "X4 Pro",
    private val beforeConfirm: () -> Unit = {},
    private val dropAfterConfirm: Boolean = false,
) {
    val code = CompletableFuture<String>()
    val end = CompletableFuture<DevicePairingEnd>()

    init {
        thread(name = "test-device-pairing", isDaemon = true) {
            try {
                Socket(InetAddress.getLoopbackAddress(), port).use { s -> run(s) }
            } catch (e: Exception) {
                end.complete(DevicePairingEnd.Lost)
                code.completeExceptionally(e)
            }
        }
    }

    private fun run(s: Socket) {
        s.soTimeout = 30_000
        val out = s.getOutputStream()
        val read = MsgReader(s.getInputStream(), PAIR_FRAME_MAX)
        send(out, listOf(Msg.PairHello(PROTOCOL_VERSION, dev.store.copyId, name)))
        val commit = read.next() as? Msg.PairCommit ?: return lost()
        val priv = ByteArray(32) { (it * 5 + 1).toByte() }
        val pub = SyncCrypto.x25519Public(priv)
        val nonce = ByteArray(16) { 9 }
        send(out, listOf(Msg.PairKey(pub, nonce)))
        val reveal = read.next() as? Msg.PairReveal ?: return lost()
        check(sha256(reveal.publicKey, reveal.nonce).contentEquals(commit.commitment))
        val t = HubPairing.transcript(dev.store.copyId, commit.copyId, name.encodeToByteArray(), commit.name.encodeToByteArray(), pub, reveal.publicKey, nonce, reveal.nonce)
        code.complete(HubPairing.codeOf(t))
        val shared = SyncCrypto.x25519(priv, reveal.publicKey)!!
        val salt = sha256(t)
        val key = SyncCrypto.hkdf(shared, salt, "CrossPDA pairing key".encodeToByteArray(), 32)
        val id = RecordId(SyncCrypto.hkdf(shared, salt, "CrossPDA pairing id".encodeToByteArray(), 16))
        val ck = SyncCrypto.confirmKey(key)
        beforeConfirm()
        send(out, listOf(Msg.PairConfirm(SyncCrypto.hmac(ck, "CrossPDA device confirm".encodeToByteArray(), salt))))
        if (dropAfterConfirm) return lost()
        when (val m = read.next()) {
            is Msg.PairConfirm -> {
                check(SyncCrypto.hmac(ck, "CrossPDA hub confirm".encodeToByteArray(), salt).contentEquals(m.hmac))
                check(dev.peers.putPairing(Pairing(id, key, commit.copyId, commit.name)))
                dev.pairingId = id
                end.complete(DevicePairingEnd.Paired)
            }
            is Msg.PairCancel -> end.complete(DevicePairingEnd.Cancelled(m.reason))
            else -> end.complete(DevicePairingEnd.Lost)
        }
    }

    /** A PairCancel instead of the next step (the hub cancelled early), or the stream ended. */
    private fun lost() {
        end.complete(DevicePairingEnd.Lost)
    }
}

private class PskClient(identity: String, psk: ByteArray) :
    PSKTlsClient(BcTlsCrypto(SecureRandom()), BasicTlsPSKIdentity(identity, psk)) {
    override fun getSupportedVersions(): Array<ProtocolVersion> = ProtocolVersion.TLSv12.only()
    override fun getSupportedCipherSuites() = intArrayOf(SUITE)
    override fun getClientExtensions(): Hashtable<*, *> {
        @Suppress("UNCHECKED_CAST")
        val ext = (super.getClientExtensions() ?: Hashtable<Int, ByteArray>()) as Hashtable<Int, ByteArray>
        ext[ExtensionType.encrypt_then_mac] = ByteArray(0)
        return ext
    }
}

/**
 * One session of [dev] with the hub's session [port] over TLS-PSK, in two
 * halves: [start] connects and sends the device's Hello (the hub then holds
 * the store, design D12); [finish] runs the rest until the device is done.
 * The key is the pairing's, as the hub holds it.
 */
class DeviceTlsSession(private val port: Int, private val dev: FakeDevice, private val key: ByteArray) {
    private var socket: Socket? = null
    private var proto: TlsClientProtocol? = null

    fun start() {
        val s = Socket(InetAddress.getLoopbackAddress(), port)
        s.soTimeout = 30_000
        val p = TlsClientProtocol(s.getInputStream(), s.getOutputStream())
        p.connect(PskClient(SyncCrypto.pskIdentity(dev.pairingId), SyncCrypto.pskKey(key)))
        socket = s
        proto = p
        send(p.outputStream, dev.start())
    }

    fun finish() {
        val p = checkNotNull(proto)
        val reader = FrameReader()
        val buf = ByteArray(4096)
        try {
            while (!dev.finished) {
                val n = p.inputStream.read(buf)
                if (n < 0) break
                for (f in reader.feed(buf.copyOf(n))) {
                    val m = Frames.decode(f)
                    if (m is Msg.Keepalive) continue
                    send(p.outputStream, dev.receive(m))
                }
            }
        } finally {
            runCatching { p.close() }
            runCatching { socket?.close() }
        }
    }

    /** Both halves at once. */
    fun run() {
        start()
        finish()
    }
}
