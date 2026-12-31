package org.crosspda.hub.net

import org.bouncycastle.tls.TlsServerProtocol
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.store.RandomSource
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.sync.ABORT_PROTOCOL_ERROR
import org.crosspda.hub.sync.FrameReader
import org.crosspda.hub.sync.Frames
import org.crosspda.hub.sync.HubSession
import org.crosspda.hub.sync.HubSync
import org.crosspda.hub.sync.IDLE_TIMEOUT_MS
import org.crosspda.hub.sync.KEEPALIVE_AFTER_MS
import org.crosspda.hub.sync.Msg
import org.crosspda.hub.sync.PROTOCOL_VERSION
import org.crosspda.hub.sync.ProtocolError
import org.crosspda.hub.sync.SessionResult
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.ServerSocket
import java.net.Socket
import java.net.SocketTimeoutException
import java.security.SecureRandom
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.Executors
import java.util.concurrent.Semaphore
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicLong
import java.util.concurrent.atomic.AtomicReference
import kotlin.concurrent.thread

// The hub's network side (docs/pim-sync-protocol.md, "Roles and ports",
// "Discovery", "Pairing", "Session security", "Timing, keepalive and cancel").

const val PORT_DISCOVERY = 47320
const val PORT_SESSION = 47321
const val PORT_PAIRING = 47322

const val PAIR_MESSAGE_TIMEOUT_MS = 10_000
const val PAIR_USER_TIMEOUT_MS = 120_000
const val TLS_HANDSHAKE_TIMEOUT_MS = 15_000
/** Connections served at once (sessions and pairing); more are closed at once. */
const val MAX_CONNECTIONS = 8
/** The largest pairing frame: PairCommit with a 64-byte name is 117 bytes. */
const val PAIR_FRAME_MAX = 512

/** 0 for a port = any free port (tests). */
data class HubPorts(val discovery: Int = PORT_DISCOVERY, val session: Int = PORT_SESSION, val pairing: Int = PORT_PAIRING)

sealed class HubEvent {
    data class Listening(val sessionPort: Int, val discoveryPort: Int) : HubEvent()
    data class PairingOpen(val port: Int) : HubEvent()
    object PairingClosed : HubEvent()
    data class PairingStep(val event: PairingEvent) : HubEvent()
    data class SessionDone(val result: SessionResult, val from: String = "", val startedBy: SessionStart = SessionStart.Device) : HubEvent()
    /** A session for [pairingId] took the store: edits queue until [SessionEnded] (design D12). */
    data class SessionStarted(val pairingId: RecordId? = null) : HubEvent()
    /** The session ended and the edits queued meanwhile are written. */
    object SessionEnded : HubEvent()
    /** [pairingId] holds a waiting connection (protocol "Waiting for the desktop"). */
    data class WaitingStarted(val pairingId: RecordId) : HubEvent()
    /** [pairingId] stopped waiting: it sent Hello, left or timed out. */
    data class WaitingEnded(val pairingId: RecordId) : HubEvent()
    /** A connection that never became a session: refused handshake, unknown pairing, I/O error. */
    data class ConnectionRefused(val from: String, val why: String) : HubEvent()
}

/**
 * What started a session: the device itself, the hub's Go after Sync now, or
 * the hub's Go after a desktop change (Sync automatically, design D14).
 */
enum class SessionStart { Device, SyncNow, Automatic }

/**
 * Listens for sessions (TLS-PSK), answers discovery and, while [openPairing]
 * is in effect, accepts one pairing connection at a time.
 *
 * Threads: one accept thread per listener, one thread per connection (at
 * most [MAX_CONNECTIONS]), one discovery thread, one timer thread per session
 * and one watchdog that closes a connection whose TLS handshake outlasts 15 s.
 * Every store access from here (a session's [HubSession.receive], a pairing
 * being stored or removed) holds [storeLock], so pairing never races a
 * session. Discovery and the TLS key lookup read a snapshot of the pairing
 * keys, so they never wait for a merge. The session timer sends Keepalive
 * while the session thread is merging and closes the connection after 30 s
 * with nothing received while it waits; writes to a connection are
 * serialised by its own lock.
 *
 * A device that sends Wait instead of Hello is held as waiting (one
 * connection per pairing, in one of the [MAX_CONNECTIONS] slots) until
 * [syncNow] sends it Go. Waiting never touches the store or [storeLock].
 */
class HubServer(
    private val sync: HubSync,
    hubName: String,
    private val random: RandomSource,
    private val ports: HubPorts = HubPorts(),
    private val bind: InetAddress? = null,
    private val onEvent: (HubEvent) -> Unit = {},
) {
    private class Keys(val key: ByteArray, val discovery: ByteArray)

    val storeLock = Any()
    val hubName = HubPairing.clipName(hubName)

    init {
        sync.onBusyChange = {
            onEvent(if (it) HubEvent.SessionStarted(sync.activePairing) else HubEvent.SessionEnded)
            // A Go held back for a running session goes out now, off this monitor.
            if (!it) scheduleGo()
        }
    }
    private val secureRandom = SecureRandom()
    internal var handshakeTimeoutMs = TLS_HANDSHAKE_TIMEOUT_MS
    internal var pairMessageTimeoutMs = PAIR_MESSAGE_TIMEOUT_MS
    /** Tests: runs just before the hub's PairConfirm is written. */
    internal var beforePairConfirm: (Socket) -> Unit = {}
    private val slots = Semaphore(MAX_CONNECTIONS)
    private val live = ConcurrentHashMap.newKeySet<Socket>()
    private val workers = ConcurrentHashMap.newKeySet<Thread>()
    private val watchdog = Executors.newSingleThreadScheduledExecutor { r -> Thread(r, "hub-watchdog").apply { isDaemon = true } }

    @Volatile private var keys: Map<RecordId, Keys> = emptyMap()
    @Volatile private var sessionSocket: ServerSocket? = null
    @Volatile private var discoverySocket: DatagramSocket? = null
    @Volatile private var pairingSocket: ServerSocket? = null
    @Volatile private var pairingConn: PairingConnection? = null
    @Volatile private var stopped = false

    /** A waiting connection; [send] and [close] act on its socket. */
    private class Waiter(val pairingId: RecordId, val send: (List<ByteArray>) -> Unit, val close: () -> Unit) {
        @Volatile var goAt = 0L
        /** Why its Go was asked for (guarded by [goLock]); Sync now wins over Automatic. */
        @Volatile var goFor = SessionStart.SyncNow
    }
    private val waiters = ConcurrentHashMap<RecordId, Waiter>()
    /**
     * Sync now's connections still to get Go, and the one whose Go is out
     * (guarded by [goLock]). Connections, not pairings: a device that left
     * and came back later doesn't get a Go asked for before.
     */
    private val goQueue = ArrayDeque<Waiter>()
    private var goCurrent: Waiter? = null
    /** No Go goes out while set (guarded by [goLock]): "Update firmware..." writes firmware (hub-firmware-update D6). */
    private var goPaused = false
    private val goLock = Any()
    /** Sends Go, off the session, connection and UI threads. */
    private val goSender = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-go").apply { isDaemon = true } }
    internal var goAnswerMs = GO_ANSWER_MS
    /** Tests: runs on the connection thread just after a waiting device's Hello was checked for a Go. */
    internal var beforeWaitingHello: () -> Unit = {}

    /** The paired devices waiting now. */
    val waiting: Set<RecordId> get() = waiters.keys.toSet()

    val sessionPort: Int get() = sessionSocket?.localPort ?: 0
    val discoveryPort: Int get() = discoverySocket?.localPort ?: 0
    val pairingPort: Int get() = pairingSocket?.localPort ?: 0
    val pairingOpen: Boolean get() = pairingSocket != null

    /** Opens the session and discovery ports. Throws if either can't be bound. */
    fun start() {
        refreshKeys()
        // No SO_REUSEADDR: on Windows it would let a second process take the port.
        val ss = ServerSocket()
        ss.bind(InetSocketAddress(bind, ports.session))
        sessionSocket = ss
        val ds = try {
            DatagramSocket(null).apply { broadcast = true; bind(InetSocketAddress(bind, ports.discovery)) }
        } catch (e: IOException) {
            ss.close()
            throw e
        }
        discoverySocket = ds
        thread(name = "hub-accept", isDaemon = true) { acceptLoop(ss) { handleSession(it) } }
        thread(name = "hub-discovery", isDaemon = true) { discoveryLoop(ds) }
        onEvent(HubEvent.Listening(ss.localPort, ds.localPort))
    }

    /** Closes every port and connection and waits (up to 5 s) for sessions to record their end. */
    fun stop() {
        stopped = true
        synchronized(goLock) { goQueue.clear() }
        closePairing()
        sessionSocket?.close()
        discoverySocket?.close()
        for (s in live) runCatching { s.close() }
        val until = System.currentTimeMillis() + 5_000
        for (t in workers) t.join((until - System.currentTimeMillis()).coerceAtLeast(1))
        watchdog.shutdownNow()
        goSender.shutdownNow()
    }

    /** "Pair a device": opens the pairing port and starts answering kind 2 discovery. */
    @Synchronized
    fun openPairing() {
        if (pairingSocket != null || stopped) return
        val ps = ServerSocket()
        ps.bind(InetSocketAddress(bind, ports.pairing))
        pairingSocket = ps
        thread(name = "hub-pair-accept", isDaemon = true) { acceptLoop(ps) { handlePairing(it) } }
        onEvent(HubEvent.PairingOpen(ps.localPort))
    }

    @Synchronized
    fun closePairing() {
        val ps = pairingSocket ?: return
        pairingSocket = null
        pairingConn?.cancel(CANCEL_USER)
        ps.close()
        onEvent(HubEvent.PairingClosed)
    }

    /** The hub's user chose Confirm (the codes match). Blocks on the network: not for the UI thread. */
    fun confirmPairing() {
        pairingConn?.confirm()
    }

    /**
     * The hub's user chose Cancel, or said the codes differ ([CANCEL_CODES_DIFFER]).
     * False if no pairing was in progress (none connected, or it already ended).
     */
    fun cancelPairing(reason: Int = CANCEL_USER): Boolean = pairingConn?.cancel(reason) ?: false

    /** The pairings held, for the window. */
    fun pairings(): List<Pairing> = synchronized(storeLock) { sync.peers.pairings.values.toList() }

    /** Removes a pairing ("Remove" in the window). False if it couldn't be written. */
    fun removePairing(id: RecordId): Boolean {
        val ok = synchronized(storeLock) { sync.peers.removePairing(id) }
        refreshKeys()
        return ok
    }

    internal fun refreshKeys() {
        keys = synchronized(storeLock) {
            sync.peers.pairings.values.associate { it.id to Keys(it.key.copyOf(), SyncCrypto.discoveryKey(it.key)) }
        }
    }

    private fun acceptLoop(ss: ServerSocket, handle: (Socket) -> Unit) {
        while (!ss.isClosed) {
            val s = try { ss.accept() } catch (_: IOException) { break }
            if (stopped || !slots.tryAcquire()) {
                runCatching { s.close() }
                continue
            }
            live += s
            val t = thread(name = "hub-conn", isDaemon = true, start = false) {
                try {
                    handle(s)
                } catch (_: Exception) {
                    // A connection's failure never reaches the accept loop.
                } finally {
                    runCatching { s.close() }
                    live -= s
                    workers -= Thread.currentThread()
                    slots.release()
                }
            }
            workers += t
            t.start()
        }
    }

    // --- Discovery ---

    private fun discoveryLoop(ds: DatagramSocket) {
        val buf = ByteArray(512)
        while (!ds.isClosed) {
            val p = DatagramPacket(buf, buf.size)
            try { ds.receive(p) } catch (_: IOException) { break }
            val reply = discoveryReply(buf.copyOf(p.length)) ?: continue
            runCatching { ds.send(DatagramPacket(reply, reply.size, p.socketAddress)) }
        }
    }

    /** The reply to a discovery request, or null to stay silent. */
    fun discoveryReply(req: ByteArray): ByteArray? {
        if (req.size < 22 || !req.copyOf(4).contentEquals(MAGIC) || req[5].toInt() != PROTOCOL_VERSION) return null
        val nonce = req.copyOfRange(6, 22)
        return when (req[4].toInt()) {
            1 -> {
                val held = keys.values
                if (held.isEmpty()) return null
                val tags = held.take(255).map { SyncCrypto.hmac(it.discovery, DISCOVER, nonce).copyOf(8) }
                header(1, sessionSocket?.localPort ?: ports.session) + byteArrayOf(tags.size.toByte()) +
                    tags.fold(ByteArray(0)) { a, t -> a + t }
            }
            2 -> {
                if (!pairingOpen) return null
                val n = hubName.encodeToByteArray()
                header(2, pairingSocket?.localPort ?: ports.pairing) + byteArrayOf(n.size.toByte()) + n
            }
            else -> null
        }
    }

    private fun header(kind: Int, port: Int) =
        MAGIC + byteArrayOf(kind.toByte(), PROTOCOL_VERSION.toByte(), port.toByte(), (port shr 8).toByte())

    // --- Sessions ---

    private fun handleSession(sock: Socket) {
        val from = sock.remoteSocketAddress.toString()
        val tls = HubTlsServer(secureRandom) { id -> keys[id]?.key }
        val proto = TlsServerProtocol(sock.getInputStream(), sock.getOutputStream())
        // A total deadline: the socket timeout alone resets with every byte.
        val deadline = watchdog.schedule({ runCatching { sock.close() } }, handshakeTimeoutMs.toLong(), TimeUnit.MILLISECONDS)
        try {
            sock.soTimeout = handshakeTimeoutMs
            proto.accept(tls)
            sock.soTimeout = 0
        } catch (e: IOException) {
            onEvent(HubEvent.ConnectionRefused(from, e.message ?: e.javaClass.simpleName))
            return
        } finally {
            deadline.cancel(false)
        }
        if (sock.isClosed) {
            onEvent(HubEvent.ConnectionRefused(from, "handshake timed out"))
            return
        }
        val id = tls.pairingId ?: run {
            onEvent(HubEvent.ConnectionRefused(from, "no pairing"))
            return
        }
        serve(id, proto.inputStream, proto.outputStream, from) { runCatching { proto.close() }; runCatching { sock.close() } }
    }

    /**
     * An authenticated connection for pairing [id]: waiting, then a session.
     * Internal for the end-to-end test, which connects the C++ device over plain TCP.
     */
    internal fun serve(id: RecordId, input: InputStream, output: OutputStream, from: String, close: () -> Unit) {
        val writeLock = Any()
        val send = { frames: List<ByteArray> ->
            synchronized(writeLock) {
                for (f in frames) output.write(f)
                output.flush()
            }
        }
        val reader = FrameReader()
        val opening = try {
            opening(id, input, reader, send, close) ?: return
        } catch (_: IOException) {
            return
        }
        val session = sync.session(id)
        try {
            runSession(session, input, reader, opening, send, close)
        } finally {
            // Sync now's next device gets Go once this session has ended (also when a Go crossed the Hello).
            opening.waiter?.let { goFinished(it) }
        }
        val start = if (opening.afterGo) opening.waiter?.goFor ?: SessionStart.SyncNow else SessionStart.Device
        session.result?.let { onEvent(HubEvent.SessionDone(it, from, start)) }
    }

    /**
     * How a session starts: its first [frames], the waiting connection it
     * came from, whether a Go was out when its Hello arrived, and whether the
     * framing broke before any frame (the session then answers Abort 8).
     */
    private class Opening(
        val frames: List<ByteArray>,
        val waiter: Waiter? = null,
        val afterGo: Boolean = false,
        val framingBroken: Boolean = false,
    )

    /**
     * Reads until a session starts (protocol "Waiting for the desktop"): the
     * frames from the first one that isn't Wait or a waiting Keepalive, or
     * null if the device left, broke the waiting rules or went silent for 30 s.
     */
    private fun opening(
        id: RecordId, input: InputStream, reader: FrameReader, send: (List<ByteArray>) -> Unit, close: () -> Unit,
    ): Opening? {
        val clock = sync.store.wallClock
        val waiting = AtomicReference<Waiter?>(null)
        val lastReceived = AtomicLong(clock.nowMs())
        val lastSent = AtomicLong(lastReceived.get())
        val done = AtomicBoolean(false)
        val timer = thread(name = "hub-wait-timer", isDaemon = true) {
            while (!done.get()) {
                try { Thread.sleep(TICK_MS) } catch (_: InterruptedException) { break }
                val now = clock.nowMs()
                val w = waiting.get()
                val goUnanswered = w != null && w.goAt != 0L && now - w.goAt > goAnswerMs
                if (now - lastReceived.get() > IDLE_TIMEOUT_MS || goUnanswered) {
                    close()
                    break
                }
                if (w != null && now - lastSent.get() >= KEEPALIVE_AFTER_MS) {
                    lastSent.set(now)
                    try { send(listOf(Frames.encode(Msg.Keepalive))) } catch (_: IOException) { close(); break }
                }
            }
        }
        var started = false
        try {
            val buf = ByteArray(16 * 1024)
            while (true) {
                val n = input.read(buf)
                if (n < 0) return null
                val frames = try {
                    reader.feed(buf, n)
                } catch (_: ProtocolError) {
                    if (waiting.get() == null) {
                        started = true
                        return Opening(emptyList(), framingBroken = true)
                    }
                    runCatching { send(listOf(Frames.encode(Msg.Abort(ABORT_PROTOCOL_ERROR, "framing")))) }
                    return null
                }
                for ((i, f) in frames.withIndex()) {
                    lastReceived.set(clock.nowMs())
                    val type = f[4].toInt() and 0xFF
                    val w = waiting.get()
                    if (w == null && type != Msg.WAIT) {
                        started = true
                        return Opening(frames.subList(i, frames.size))
                    }
                    val m = try { Frames.decode(f) } catch (_: ProtocolError) { null }
                    when {
                        w == null -> {
                            lastSent.set(clock.nowMs())
                            waiting.set(Waiter(id, send, close).also { startWaiting(it) })
                        }
                        m is Msg.Keepalive -> {}
                        m is Msg.Hello -> {
                            started = true
                            val afterGo = w.goAt != 0L
                            beforeWaitingHello()
                            return Opening(frames.subList(i, frames.size), w, afterGo)
                        }
                        m is Msg.Abort -> return null
                        else -> {
                            runCatching { send(listOf(Frames.encode(Msg.Abort(ABORT_PROTOCOL_ERROR, "unexpected message")))) }
                            return null
                        }
                    }
                }
            }
        } finally {
            done.set(true)
            timer.interrupt()
            waiting.get()?.let { endWaiting(it, sessionFollows = started) }
            if (!started) close()
        }
    }

    private fun startWaiting(w: Waiter) {
        val old = waiters.put(w.pairingId, w)
        if (old == null) {
            onEvent(HubEvent.WaitingStarted(w.pairingId))
            return
        }
        // A newer Wait replaces the older connection, which never sent Hello:
        // a Go asked for it (out or queued) goes to the new one instead.
        val resend = synchronized(goLock) {
            val i = goQueue.indexOf(old)
            if (i >= 0) goQueue[i] = w
            (goCurrent === old).also {
                if (it) {
                    goCurrent = null
                    goQueue.addFirst(w)
                }
            }
        }
        old.close()
        if (resend) scheduleGo()
    }

    /** [w] stopped waiting. Unless its session follows (Sync now moves on when that ends), Sync now moves on. */
    private fun endWaiting(w: Waiter, sessionFollows: Boolean) {
        if (waiters.remove(w.pairingId, w)) onEvent(HubEvent.WaitingEnded(w.pairingId))
        if (!sessionFollows) goFinished(w)
    }

    /**
     * Sync now: sends Go to each of [ids] that is waiting, one at a time; the
     * next once the previous session ended (or that device stopped waiting),
     * and none while another session runs; null [ids]: every device waiting
     * now. Returns at once with how many devices were queued; Go is sent on
     * its own thread. [start] says why, for the session's
     * [HubEvent.SessionDone]: a Sync now asked for a device already queued,
     * or whose Go is already out, by automatic sync makes it a Sync now.
     */
    fun syncNow(ids: Collection<RecordId>? = null, start: SessionStart = SessionStart.SyncNow): Int {
        require(start != SessionStart.Device)
        val queued = synchronized(goLock) {
            val asked = (ids ?: waiters.keys.toList()).mapNotNull { waiters[it] }
            if (start == SessionStart.SyncNow) {
                asked.filter { it in goQueue }.forEach { it.goFor = start }
                // Its Go is already out (its session may have begun): that session is the Sync now.
                goCurrent?.takeIf { ids == null || it.pairingId in ids }?.goFor = start
            }
            val add = asked.filter { it !in goQueue && goCurrent !== it }
            add.forEach { it.goFor = start }
            goQueue.addAll(add)
            add.size
        }
        scheduleGo()
        return queued
    }

    /** Holds back every Go, queued or asked for later, until [resumeGo]. A Go already out is not recalled: see [goIdle]. */
    fun pauseGo() {
        synchronized(goLock) { goPaused = true }
    }

    /** Ends [pauseGo]; Go queued meanwhile goes out. */
    fun resumeGo() {
        synchronized(goLock) { goPaused = false }
        scheduleGo()
    }

    /** No Go is out waiting for its session, and no session runs. Sessions a device starts on its own are not held back. */
    val goIdle: Boolean get() = synchronized(goLock) { goCurrent == null } && !sync.busy

    private fun goFinished(w: Waiter) {
        val wasCurrent = synchronized(goLock) {
            (goCurrent === w).also { if (it) goCurrent = null }
        }
        if (wasCurrent) scheduleGo()
    }

    /** Runs [advanceGo] on [goSender]; dropped once the server stopped. */
    private fun scheduleGo() {
        runCatching { goSender.execute { advanceGo() } }
    }

    private fun advanceGo() {
        while (true) {
            val w = synchronized(goLock) {
                if (goCurrent != null || stopped || sync.busy || goPaused) return
                var next: Waiter? = null
                // A connection that stopped waiting since Sync now was asked is skipped.
                while (next == null && goQueue.isNotEmpty()) next = goQueue.removeFirst().takeIf { waiters[it.pairingId] === it }
                next?.also { it.goAt = sync.store.wallClock.nowMs(); goCurrent = it } ?: return
            }
            try {
                w.send(listOf(Frames.encode(Msg.Go)))
                return
            } catch (_: IOException) {
                w.close()
                synchronized(goLock) { if (goCurrent === w) goCurrent = null }
            }
        }
    }

    /** Feeds [input] to [session] until it closes; [close] drops the connection. Visible for tests. */
    internal fun runSession(session: HubSession, input: InputStream, output: OutputStream, close: () -> Unit) {
        val writeLock = Any()
        runSession(session, input, FrameReader(), Opening(emptyList()), { frames ->
            synchronized(writeLock) {
                for (f in frames) output.write(f)
                output.flush()
            }
        }, close)
    }

    /** Feeds [first]'s frames then [input] to [session] until it closes; [close] drops the connection. */
    private fun runSession(
        session: HubSession, input: InputStream, reader: FrameReader, first: Opening,
        send: (List<ByteArray>) -> Unit, close: () -> Unit,
    ) {
        val busy = AtomicBoolean(false)
        val done = AtomicBoolean(false)
        val timer = thread(name = "hub-session-timer", isDaemon = true) {
            while (!done.get()) {
                try { Thread.sleep(TICK_MS) } catch (_: InterruptedException) { break }
                val now = sync.store.wallClock.nowMs()
                if (busy.get()) {
                    val k = session.keepaliveIfIdle(now) ?: continue
                    try { send(listOf(k)) } catch (_: IOException) { close(); break }
                } else if (session.idleExpired(now)) {
                    close()
                    break
                }
            }
        }
        fun feed(frames: List<ByteArray>) {
            for (frame in frames) {
                busy.set(true)
                val out = try { synchronized(storeLock) { session.receive(frame) } } finally { busy.set(false) }
                send(out)
                if (session.closed) break
            }
        }
        try {
            if (first.framingBroken) throw ProtocolError("bad length")
            feed(first.frames)
            val buf = ByteArray(16 * 1024)
            while (!session.closed) {
                val n = input.read(buf)
                if (n < 0) break
                feed(reader.feed(buf, n))
            }
        } catch (e: ProtocolError) {
            // A bad frame length: the stream can't be read further.
            runCatching { send(synchronized(storeLock) { session.streamError(e.message ?: "framing") }) }
        } catch (_: IOException) {
            // Dropped or closed by the timer: connectionLost below records it.
        } finally {
            done.set(true)
            timer.interrupt()
            synchronized(storeLock) { session.connectionLost() }
            close()
        }
    }

    // --- Pairing ---

    private fun handlePairing(sock: Socket) {
        val conn = synchronized(this) {
            if (pairingConn != null) null else PairingConnection(sock).also { pairingConn = it }
        } ?: return
        try {
            conn.run()
        } finally {
            synchronized(this) { if (pairingConn === conn) pairingConn = null }
        }
    }

    private inner class PairingConnection(private val sock: Socket) {
        private val out = sock.getOutputStream()
        private val pairing = HubPairing(sync.peers, sync.store.copyId, hubName, random, { e ->
            onEvent(HubEvent.PairingStep(e))
        }, lock = storeLock)

        fun run() {
            // Total deadlines, not per read: 10 s per message, 120 s for steps 5-7.
            var deadline = System.currentTimeMillis() + pairMessageTimeoutMs
            var userDeadline = 0L
            try {
                val input = sock.getInputStream()
                val reader = FrameReader(PAIR_FRAME_MAX)
                val buf = ByteArray(1024)
                while (!pairing.finished) {
                    val left = deadline - System.currentTimeMillis()
                    val n = if (left <= 0) null else try {
                        sock.soTimeout = left.toInt()
                        input.read(buf)
                    } catch (_: SocketTimeoutException) {
                        null
                    }
                    if (n == null) {
                        step { pairing.userCancel(CANCEL_TIMEOUT) }
                        break
                    }
                    if (n < 0) break
                    val frames = try {
                        reader.feed(buf, n)
                    } catch (_: ProtocolError) {
                        step { pairing.userCancel(CANCEL_MALFORMED) }
                        break
                    }
                    for (frame in frames) {
                        val m = try { Frames.decode(frame) } catch (_: Exception) { null }
                        step { if (m == null) pairing.userCancel(CANCEL_MALFORMED) else pairing.receive(m) }
                        if (pairing.finished) break
                    }
                    val now = System.currentTimeMillis()
                    deadline = if (pairing.waitingForUser) {
                        if (userDeadline == 0L) userDeadline = now + PAIR_USER_TIMEOUT_MS
                        userDeadline
                    } else if (frames.isNotEmpty()) now + pairMessageTimeoutMs else deadline
                }
            } catch (_: Exception) {
                // Dropped.
            } finally {
                pairing.lost()
                runCatching { sock.close() }
            }
        }

        fun confirm() {
            fromUser { pairing.userConfirm() }
        }

        /** False if the pairing had already ended. */
        fun cancel(reason: Int): Boolean = fromUser { pairing.userCancel(reason) }

        /** True if [f] made messages (sent or not). */
        private fun fromUser(f: () -> List<Msg>): Boolean {
            var made = false
            runCatching { step { f().also { made = it.isNotEmpty() } } }
            if (pairing.finished) runCatching { sock.close() }
            return made
        }

        /** Makes and sends the messages under one lock, so the reader and the user's choice can't reorder them. */
        private fun step(f: () -> List<Msg>) = synchronized(out) { send(f()) }

        /** Sends, then reports a finished pairing (only once its PairConfirm is out). */
        private fun send(msgs: List<Msg>) {
            val confirm = msgs.any { it is Msg.PairConfirm }
            try {
                synchronized(out) {
                    if (confirm) beforePairConfirm(sock)
                    for (m in msgs) out.write(Frames.encode(m))
                    out.flush()
                }
            } catch (e: IOException) {
                // Stored but maybe not on the device: keep it (a re-pair replaces it) and say so.
                if (confirm) {
                    refreshKeys()
                    pairing.confirmNotSent()
                }
                throw e
            }
            if (confirm) {
                refreshKeys()
                pairing.confirmSent()
            }
        }
    }

    companion object {
        val MAGIC = "CPDS".encodeToByteArray()
        private val DISCOVER = "CrossPDA discover".encodeToByteArray()
        private const val TICK_MS = 500L
        /** A device that hasn't answered Go with Hello by then is dropped, so Sync now moves on. */
        private const val GO_ANSWER_MS = IDLE_TIMEOUT_MS
    }
}
