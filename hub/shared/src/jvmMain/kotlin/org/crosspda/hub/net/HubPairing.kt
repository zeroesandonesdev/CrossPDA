package org.crosspda.hub.net

import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.store.RandomSource
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.sha256
import org.crosspda.hub.sync.Msg
import org.crosspda.hub.sync.PROTOCOL_VERSION
import java.security.MessageDigest

const val CANCEL_USER = 1
const val CANCEL_CODES_DIFFER = 2
const val CANCEL_KEY_CHECK = 3
const val CANCEL_CONFIRM_CHECK = 4
const val CANCEL_TIMEOUT = 5
const val CANCEL_MALFORMED = 6

sealed class PairingEvent {
    /** Show [code] (6 digits) and ask the user to compare it with the device's. */
    data class Code(val code: String, val deviceName: String) : PairingEvent()
    data class Paired(val deviceName: String, val pairingId: RecordId) : PairingEvent()
    /**
     * [byDevice]: the device sent PairCancel or dropped; otherwise this side
     * cancelled with [reason]. [saveFailed]: the hub couldn't store the pairing.
     */
    data class Cancelled(val reason: Int, val byDevice: Boolean, val saveFailed: Boolean = false) : PairingEvent()
    /**
     * The pairing was stored but the hub's PairConfirm couldn't be sent, so
     * the device may not have it. It is kept: if the device didn't finish, it
     * pairs again and that pairing replaces this one (one per device copy).
     */
    data class Unconfirmed(val deviceName: String, val pairingId: RecordId) : PairingEvent()
}

/**
 * The hub's side of pairing (docs/pim-sync-protocol.md, "Pairing"), with no
 * transport: feed each message to [receive] and send what it returns; the
 * user's choice goes to [userConfirm] or [userCancel]. The pairing is stored
 * (in [peers]) before the hub's PairConfirm is returned; call [confirmSent]
 * once it has been sent to report [PairingEvent.Paired]. Storing it removes
 * older pairings with the same device copy ID (a re-pair), as the device does.
 * [privateKey] and [nonce] are for tests; normally they are random.
 */
class HubPairing(
    private val peers: SyncFile,
    private val hubCopyId: CopyId,
    hubName: String,
    random: RandomSource,
    private val onEvent: (PairingEvent) -> Unit = {},
    privateKey: ByteArray? = null,
    nonce: ByteArray? = null,
    /** Held while the pairing is stored (the server's store lock). */
    private val lock: Any = Any(),
) {
    private enum class State { AwaitHello, AwaitKey, AwaitConfirms, Done }

    private val name: String = clipName(hubName)
    private val priv = privateKey ?: random.bytes(32)
    private val pub = SyncCrypto.x25519Public(priv)
    private val hubNonce = nonce ?: random.bytes(16)
    private var state = State.AwaitHello
    private var deviceCopyId = CopyId.ZERO
    private var deviceName = ByteArray(0)
    private var key = ByteArray(0)
    private var pairingId = RecordId.ZERO
    private var salt = ByteArray(0)
    private var deviceConfirmed = false
    private var userConfirmed = false
    private var paired = false

    var code: String? = null
        private set

    /** True while waiting for the users (steps 5-7: up to 120 s, not 10 s). */
    val waitingForUser: Boolean @Synchronized get() = state == State.AwaitConfirms
    val finished: Boolean @Synchronized get() = state == State.Done

    @Synchronized
    fun receive(m: Msg): List<Msg> {
        if (state == State.Done) return emptyList()
        return when {
            m is Msg.PairCancel -> { state = State.Done; wipe(); onEvent(PairingEvent.Cancelled(m.reason, true)); emptyList() }
            // Ignored, as the device ignores it (it isn't a pairing message, but costs nothing).
            m is Msg.Keepalive -> emptyList()
            state == State.AwaitHello && m is Msg.PairHello -> hello(m)
            state == State.AwaitKey && m is Msg.PairKey -> key(m)
            state == State.AwaitConfirms && m is Msg.PairConfirm && !deviceConfirmed -> deviceConfirm(m)
            else -> cancel(CANCEL_MALFORMED)
        }
    }

    @Synchronized
    fun userConfirm(): List<Msg> {
        if (state != State.AwaitConfirms) return emptyList()
        userConfirmed = true
        return if (deviceConfirmed) finish() else emptyList()
    }

    @Synchronized
    fun userCancel(reason: Int = CANCEL_USER): List<Msg> = if (state == State.Done) emptyList() else cancel(reason)

    /** The connection dropped before pairing finished: shown as cancelled by the device. */
    @Synchronized
    fun lost() {
        if (state == State.Done) return
        state = State.Done
        wipe()
        onEvent(PairingEvent.Cancelled(CANCEL_USER, true))
    }

    /** The hub's PairConfirm went out: report the pairing. */
    @Synchronized
    fun confirmSent() {
        if (!paired) return
        paired = false
        onEvent(PairingEvent.Paired(deviceName.decodeToString(), pairingId))
    }

    /** The hub's PairConfirm couldn't be sent: report it, as the device may not be paired. */
    @Synchronized
    fun confirmNotSent() {
        if (!paired) return
        paired = false
        onEvent(PairingEvent.Unconfirmed(deviceName.decodeToString(), pairingId))
    }

    private fun cancel(reason: Int, saveFailed: Boolean = false): List<Msg> {
        state = State.Done
        wipe()
        onEvent(PairingEvent.Cancelled(reason, false, saveFailed))
        return listOf(Msg.PairCancel(reason))
    }

    private fun wipe() {
        priv.fill(0)
        key.fill(0)
    }

    private fun hello(h: Msg.PairHello): List<Msg> {
        val n = h.nameBytes.size
        if (h.protocol != PROTOCOL_VERSION || n < 1 || n > 64) return cancel(CANCEL_MALFORMED)
        deviceCopyId = h.copyId
        deviceName = h.nameBytes
        state = State.AwaitKey
        return listOf(Msg.PairCommit(PROTOCOL_VERSION, hubCopyId, name, sha256(pub, hubNonce)))
    }

    private fun key(k: Msg.PairKey): List<Msg> {
        val shared = SyncCrypto.x25519(priv, k.publicKey) ?: return cancel(CANCEL_KEY_CHECK)
        priv.fill(0)
        val t = transcript(deviceCopyId, hubCopyId, deviceName, name.encodeToByteArray(), k.publicKey, pub, k.nonce, hubNonce)
        salt = sha256(t)
        code = codeOf(t)
        key = SyncCrypto.hkdf(shared, salt, "CrossPDA pairing key".encodeToByteArray(), 32)
        pairingId = RecordId(SyncCrypto.hkdf(shared, salt, "CrossPDA pairing id".encodeToByteArray(), 16))
        shared.fill(0)
        state = State.AwaitConfirms
        onEvent(PairingEvent.Code(code!!, deviceName.decodeToString()))
        return listOf(Msg.PairReveal(pub, hubNonce))
    }

    private fun deviceConfirm(c: Msg.PairConfirm): List<Msg> {
        val want = SyncCrypto.hmac(SyncCrypto.confirmKey(key), "CrossPDA device confirm".encodeToByteArray(), salt)
        if (!MessageDigest.isEqual(want, c.hmac)) return cancel(CANCEL_CONFIRM_CHECK)
        deviceConfirmed = true
        return if (userConfirmed) finish() else emptyList()
    }

    private fun finish(): List<Msg> {
        // Stored first: if the hub's PairConfirm is lost, the device simply pairs again.
        val stored = synchronized(lock) {
            peers.putPairing(Pairing(pairingId, key.copyOf(), deviceCopyId, deviceName.decodeToString())) &&
                // A re-pair replaces the device's old pairing; the hub keeps one per device copy.
                peers.pairings.values.filter { it.peerCopyId == deviceCopyId && it.id != pairingId }.all { peers.removePairing(it.id) }
        }
        if (!stored) return cancel(CANCEL_USER, saveFailed = true)
        val confirm = SyncCrypto.hmac(SyncCrypto.confirmKey(key), "CrossPDA hub confirm".encodeToByteArray(), salt)
        state = State.Done
        paired = true
        wipe()
        return listOf(Msg.PairConfirm(confirm))
    }

    companion object {
        fun clipName(s: String): String {
            var n = s.ifEmpty { "Desktop" }
            while (n.encodeToByteArray().size > 64) n = n.dropLast(1)
            return n
        }

        fun transcript(
            deviceCopy: CopyId, hubCopy: CopyId, dn: ByteArray, hn: ByteArray,
            devicePub: ByteArray, hubPub: ByteArray, deviceNonce: ByteArray, hubNonce: ByteArray,
        ): ByteArray {
            return "CrossPDA pair v1".encodeToByteArray() + deviceCopy.bytes() + hubCopy.bytes() +
                byteArrayOf(dn.size.toByte()) + dn + byteArrayOf(hn.size.toByte()) + hn +
                devicePub + hubPub + deviceNonce + hubNonce
        }

        /** The 6-digit code: the first 4 bytes of SHA-256("CrossPDA pair code" ‖ T) as a little-endian u32, mod 1,000,000. */
        fun codeOf(t: ByteArray): String {
            val h = sha256("CrossPDA pair code".encodeToByteArray(), t)
            val v = (h[0].toLong() and 0xFF) or ((h[1].toLong() and 0xFF) shl 8) or
                ((h[2].toLong() and 0xFF) shl 16) or ((h[3].toLong() and 0xFF) shl 24)
            return (v % 1_000_000).toString().padStart(6, '0')
        }
    }
}
