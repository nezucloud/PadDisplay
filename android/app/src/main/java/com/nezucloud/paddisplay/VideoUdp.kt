// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.os.Process
import android.util.Log
import java.io.IOException
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.SocketTimeoutException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.GeneralSecurityException
import javax.crypto.Cipher
import javax.crypto.spec.GCMParameterSpec
import javax.crypto.spec.SecretKeySpec

/**
 * The video's own way from the PC, for links that lose packets: over TCP one lost packet holds back every frame behind it. The PC
 * sends its keys over TLS ([offer], the payload of VIDEO_KEY) and this answers with its port. Everything but the frames between two
 * keyframes stays on the TLS connection. [assembler] is shared with the thread that reads that, both hold [lock] for it.
 */
class VideoUdp(
    offer: ByteBuffer, pc: InetAddress, local: InetAddress,
    private val lock: Any,
    private val assembler: FrameAssembler,
    private val onFailure: (Exception) -> Unit,
) {
    private companion object {
        const val TAG = "PadUdp"
        const val MOST_DATAGRAM_BYTES = 2048
        const val NUMBER_BYTES = 8
        const val TAG_BYTES = 16
        const val LOOK_AGAIN_MS = 2 // for what is missing, while something is
    }

    private val socket = DatagramSocket(InetSocketAddress(local, 0))
    private val fromPc: SecretKeySpec
    private val toPc: SecretKeySpec
    val port get() = socket.localPort

    init {
        val pcPort = offer.short.toInt() and 0xFFFF
        fromPc = readKey(offer)
        toPc = readKey(offer)
        socket.receiveBufferSize = 4 shl 20 // a frame comes in one burst
        socket.trafficClass = 0xA0 // as for the TCP connection
        socket.connect(pc, pcPort) // nobody else is listened to
    }

    fun start() {
        Thread({ receive() }, "pd-video-udp").apply { priority = Thread.MAX_PRIORITY }.start()
    }

    fun close() = socket.close() // wakes the thread

    private fun readKey(from: ByteBuffer) = SecretKeySpec(ByteArray(16).also { from.get(it) }, "AES")

    private fun receive() {
        try {
            Process.setThreadPriority(Process.THREAD_PRIORITY_URGENT_DISPLAY)
            val opener = Cipher.getInstance("AES/GCM/NoPadding")
            val packet = DatagramPacket(ByteArray(MOST_DATAGRAM_BYTES), MOST_DATAGRAM_BYTES)
            val plain = ByteArray(MOST_DATAGRAM_BYTES)
            val pieces = ByteBuffer.wrap(plain).order(ByteOrder.LITTLE_ENDIAN)
            val reports = Reports()
            while (true) {
                packet.length = MOST_DATAGRAM_BYTES
                val length = if (await(packet)) open(opener, packet, plain) else 0
                val now = System.nanoTime() / 1000
                val report = synchronized(lock) {
                    if (length > 0) {
                        pieces.limit(length).position(0)
                        assembler.onPiece(pieces, now)
                    }
                    reports.fill(assembler, now)
                }
                if (report) reports.send()
            }
        } catch (e: IOException) {
            Log.i(TAG, "ended: $e") // closed, most often
        } catch (e: Exception) {
            onFailure(e)
        }
    }

    /** False = nothing came for a moment while something is missing. */
    private fun await(packet: DatagramPacket): Boolean {
        val waiting = synchronized(lock) { assembler.isWaiting }
        socket.soTimeout = if (waiting) LOOK_AGAIN_MS else 0
        return try {
            socket.receive(packet)
            true
        } catch (_: SocketTimeoutException) {
            false
        }
    }

    /** The length of what was in it, or 0 if it is not from the PC. */
    private fun open(opener: Cipher, packet: DatagramPacket, plain: ByteArray): Int {
        if (packet.length < NUMBER_BYTES + TAG_BYTES) return 0
        return try {
            opener.init(Cipher.DECRYPT_MODE, fromPc, GCMParameterSpec(TAG_BYTES * 8, nonce(packet.data)))
            opener.doFinal(packet.data, NUMBER_BYTES, packet.length - NUMBER_BYTES, plain, 0)
        } catch (_: GeneralSecurityException) {
            0
        }
    }

    /** The datagram's number behind four zero bytes. Each direction has its own key, so a number is never used twice. */
    private fun nonce(datagram: ByteArray) = ByteArray(12).also { System.arraycopy(datagram, 0, it, 4, NUMBER_BYTES) }

    private inner class Reports {
        private val sealer = Cipher.getInstance("AES/GCM/NoPadding")
        private val plain = ByteBuffer.allocate(FrameAssembler.MOST_REPORT_BYTES).order(ByteOrder.LITTLE_ENDIAN)
        private val sealed = ByteBuffer.allocate(NUMBER_BYTES + FrameAssembler.MOST_REPORT_BYTES + TAG_BYTES).order(ByteOrder.LITTLE_ENDIAN)
        private val packet = DatagramPacket(sealed.array(), 0)
        private var number = 0L

        fun fill(assembler: FrameAssembler, nowUs: Long): Boolean {
            plain.clear()
            assembler.writeReport(plain, nowUs)
            return plain.position() > 0
        }

        fun send() {
            sealed.putLong(0, ++number)
            sealer.init(Cipher.ENCRYPT_MODE, toPc, GCMParameterSpec(TAG_BYTES * 8, nonce(sealed.array())))
            packet.length = NUMBER_BYTES + sealer.doFinal(plain.array(), 0, plain.position(), sealed.array(), NUMBER_BYTES)
            socket.send(packet)
        }
    }
}
