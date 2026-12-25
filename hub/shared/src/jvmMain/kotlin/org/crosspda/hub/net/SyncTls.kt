package org.crosspda.hub.net

import org.bouncycastle.tls.AlertDescription
import org.bouncycastle.tls.CipherSuite
import org.bouncycastle.tls.NamedGroup
import org.bouncycastle.tls.PSKTlsServer
import org.bouncycastle.tls.ProtocolVersion
import org.bouncycastle.tls.TlsFatalAlert
import org.bouncycastle.tls.TlsPSKIdentityManager
import org.bouncycastle.tls.crypto.impl.bc.BcTlsCrypto
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.hexToBytes
import java.security.SecureRandom
import java.util.Hashtable

// docs/pim-sync-protocol.md, "Session security": TLS 1.2, only
// TLS-ECDHE-PSK-WITH-AES-128-CBC-SHA256, encrypt-then-MAC required,
// x25519 then secp256r1, no certificates.

const val SUITE = CipherSuite.TLS_ECDHE_PSK_WITH_AES_128_CBC_SHA256

/** The pairing ID from a PSK identity: exactly 32 lowercase hex characters. */
fun pairingIdOf(identity: ByteArray): RecordId? {
    val s = identity.decodeToString()
    if (s.length != 32 || s.any { it !in '0'..'9' && it !in 'a'..'f' }) return null
    return RecordId(hexToBytes(s) ?: return null)
}

/**
 * The hub's TLS server for one connection. [pskFor] returns the pairing key
 * for a pairing ID, or null for an unknown one (the handshake then fails with
 * unknown_psk_identity). [pairingId] is set once the client's identity matched.
 */
class HubTlsServer(random: SecureRandom, private val keyFor: (RecordId) -> ByteArray?) :
    PSKTlsServer(BcTlsCrypto(random), null) {
    @Volatile var pairingId: RecordId? = null
        private set

    private val identities = object : TlsPSKIdentityManager {
        override fun getHint(): ByteArray? = null
        override fun getPSK(identity: ByteArray): ByteArray? {
            val id = pairingIdOf(identity) ?: return null
            val key = keyFor(id) ?: return null
            pairingId = id
            return SyncCrypto.pskKey(key)
        }
    }

    init {
        pskIdentityManager = identities
    }

    override fun getSupportedVersions(): Array<ProtocolVersion> = ProtocolVersion.TLSv12.only()
    override fun getSupportedCipherSuites(): IntArray = intArrayOf(SUITE)
    override fun getSupportedGroups(): IntArray = intArrayOf(NamedGroup.x25519, NamedGroup.secp256r1)
    override fun preferLocalSupportedGroups() = true

    // The device's wolfSSL sends no renegotiation_info (RFC 5746) and Bouncy Castle refuses such a
    // client by default. Neither side ever renegotiates, so there is nothing for it to protect.
    override fun notifySecureRenegotiation(secureRenegotiation: Boolean) {}

    override fun processClientExtensions(clientExtensions: Hashtable<*, *>?) {
        super.processClientExtensions(clientExtensions)
        if (!encryptThenMACOffered) throw TlsFatalAlert(AlertDescription.handshake_failure)
    }
}
