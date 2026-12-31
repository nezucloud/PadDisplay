// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import java.io.BufferedInputStream
import java.io.BufferedOutputStream
import java.io.DataInputStream
import java.io.IOException
import java.net.InetSocketAddress
import java.net.Socket
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit

/**
 * TCP link to the host. A reader thread parses host messages and calls [Listener] on that
 * thread; outgoing messages are queued and written by a writer thread (safe from the UI thread).
 * With a [trust] (every connection except USB) the link is TLS, pinned to the PC's certificate.
 */
class Connection(private val host: String, private val port: Int, private val trust: HostTrust?, private val listener: Listener) {

    interface Listener {
        fun onFingerprintChanged(fingerprint: String)
        fun onHostHello(version: Int, codec: Int, width: Int, height: Int, fps: Int, bitrateKbps: Int)
        fun onConfig(data: ByteArray, length: Int)
        fun onFrame(ptsUs: Long, keyframe: Boolean, data: ByteArray, offset: Int, length: Int)
        fun onPatch(payload: ByteArray, length: Int, isMove: Boolean)
        fun onPing(rttUs: Int, bitrateKbps: Int)
        fun onError(code: Int, message: String)
        fun onRumble(index: Int, large: Int, small: Int)
        fun onNotice(message: String)
        fun onCursorImage(image: CursorImage)
        fun onCursorMove(visible: Boolean, x: Int, y: Int) // in pixels of the video frame
        fun onLockState(state: Int) // Protocol.LOCK_*: does the PC wait for its password, and what covers the field
        fun onSent() // writer thread: everything that was queued is written
        fun onClosed(connection: Connection, reason: String?) // reason null: closed on purpose, by close() or an error from the PC
    }

    companion object {
        private const val TAG = "PadConn"
        // An older PadDisplay on the PC treats the TLS hello as garbage and hangs up, which looks like any other handshake failure.
        const val HANDSHAKE_FAILED = "Could not make a secure connection. If PadDisplay on the PC is older than this app, update it there."
    }

    private val queue = LinkedBlockingQueue<ByteArray>()
    private val bye = Protocol.message(Protocol.BYE, 0) // compared by identity: the writer's last message
    @Volatile private var socket: Socket? = null
    @Volatile private var rawSocket: Socket? = null // the TCP socket under the TLS one
    @Volatile private var closed = false
    @Volatile private var closing = false // close() was called: only the goodbye goes out still
    /** It ended by a bug in this app, not by the network: connecting again would only meet the same bug. */
    @Volatile var endedByBug = false
        private set
    private var reader: Thread? = null

    /** Frames and patches come from two threads once the video has its own way. */
    private val videoLock = Any()
    private var videoUdp: VideoUdp? = null // reader thread only
    private val assembler = FrameAssembler { frame, length ->
        listener.onFrame(ByteBuffer.wrap(frame).order(ByteOrder.LITTLE_ENDIAN).getLong(0), false, frame, 9, length - 9)
    }
    @Volatile private var writer: Thread? = null

    fun start(hello: ByteArray) {
        reader = Thread({ readLoop(hello) }, "pd-reader").apply {
            priority = Thread.MAX_PRIORITY
            start()
        }
    }

    fun send(msg: ByteArray) {
        if (!closed && !closing) queue.offer(msg)
    }

    /**
     * Ends the connection on purpose (UI thread, never blocks). The writer thread says BYE after what is still queued (the
     * keys being let go), so the PC knows no reconnect is coming, and hangs up. A writer stuck on a stalled link is cut off.
     */
    fun close() {
        if (closing) return
        closing = true
        if (writer == null) { // not connected yet: nothing to say goodbye on
            closed = true
            Tls.hangUp(rawSocket)
            return
        }
        queue.offer(bye)
        Handler(Looper.getMainLooper()).postDelayed({
            closed = true
            Tls.hangUp(rawSocket)
        }, 500)
    }

    private fun readLoop(hello: ByteArray) {
        var reason: String? = null
        var handshaking = false
        try {
            val raw = Socket()
            rawSocket = raw
            socket = raw
            raw.tcpNoDelay = true
            raw.trafficClass = 0xA0 // DSCP CS5 -> Wi-Fi WMM video access category
            raw.receiveBufferSize = 1 shl 20
            raw.sendBufferSize = 64 shl 10
            raw.soTimeout = 10_000 // host pings every 500 ms
            val t0 = SystemClock.elapsedRealtime()
            raw.connect(InetSocketAddress(host, port), 3000)
            Log.i(TAG, "connected to $host:$port in ${SystemClock.elapsedRealtime() - t0} ms")
            if (closed) return
            val s: Socket = if (trust != null) {
                val t1 = SystemClock.elapsedRealtime()
                handshaking = true
                val ssl = Tls.wrap(raw, host, port, trust)
                handshaking = false
                socket = ssl
                Log.i(TAG, "TLS ${ssl.session.protocol} ${ssl.session.cipherSuite} in ${SystemClock.elapsedRealtime() - t1} ms")
                ssl
            } else raw
            if (closed) return
            s.getOutputStream().apply { write(hello); flush() }
            writer = Thread({ writeLoop(s) }, "pd-writer").apply {
                priority = Thread.MAX_PRIORITY // touch, keys and acks: the PC waits for each of them
                start()
            }

            val input = DataInputStream(BufferedInputStream(s.getInputStream(), 256 shl 10))
            val header = ByteArray(Protocol.HEADER_SIZE)
            val hb = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
            var payload = ByteArray(512 shl 10)
            var pb = ByteBuffer.wrap(payload).order(ByteOrder.LITTLE_ENDIAN)
            var firstMessage = true
            var firstFrame = true
            while (!closed) {
                input.readFully(header)
                val type = header[0].toInt() and 0xFF
                val len = hb.getInt(1)
                if (len < 0 || len > 64 shl 20) throw IOException("bad message length $len")
                if (len > payload.size) {
                    payload = ByteArray(len + (len shr 1))
                    pb = ByteBuffer.wrap(payload).order(ByteOrder.LITTLE_ENDIAN)
                }
                input.readFully(payload, 0, len)
                // Anything but an error means the PC accepted the PIN, so this is the PC to remember.
                if (firstMessage && type != Protocol.ERROR) trust?.confirm()
                if (firstMessage || (firstFrame && type == Protocol.FRAME)) {
                    Log.i(TAG, "first ${if (type == Protocol.FRAME) "frame" else "message 0x%02x".format(type)} " +
                        "${SystemClock.elapsedRealtime() - t0} ms after connect")
                    firstMessage = false
                    if (type == Protocol.FRAME) firstFrame = false
                }
                when (type) {
                    Protocol.HOST_HELLO -> if (len >= 12) {
                        synchronized(videoLock) { assembler.ignoreUntilKeyframe() }
                        listener.onHostHello(
                            pb.getShort(0).toInt() and 0xFFFF,
                            payload[2].toInt() and 0xFF,
                            pb.getShort(3).toInt() and 0xFFFF,
                            pb.getShort(5).toInt() and 0xFFFF,
                            payload[7].toInt() and 0xFF,
                            pb.getInt(8),
                        )
                    }
                    Protocol.CONFIG -> listener.onConfig(payload, len)
                    Protocol.FRAME -> if (len > 9) {
                        val pts = pb.getLong(0)
                        val keyframe = (payload[8].toInt() and 1) != 0
                        synchronized(videoLock) {
                            if (keyframe) assembler.onKeyframe()
                            listener.onFrame(pts, keyframe, payload, 9, len - 9)
                        }
                        // Ack after the frame is queued to the decoder; the host limits unacked frames,
                        // which keeps the network queue (and so latency) to a few frames.
                        send(Protocol.message(Protocol.FRAME_ACK, 8) { it.putLong(pts) })
                    }
                    Protocol.PATCH, Protocol.MOVE -> synchronized(videoLock) { listener.onPatch(payload, len, type == Protocol.MOVE) }
                    Protocol.VIDEO_KEY -> if (len >= 34 && trust != null) openVideoUdp(pb, raw)
                    Protocol.PING -> if (len >= 16) {
                        val hostTime = pb.getLong(0)
                        send(Protocol.message(Protocol.PONG, 8) { it.putLong(hostTime) })
                        listener.onPing(pb.getInt(8), pb.getInt(12))
                    }
                    Protocol.RUMBLE -> if (len >= 3) listener.onRumble(
                        payload[0].toInt() and 0xFF, payload[1].toInt() and 0xFF, payload[2].toInt() and 0xFF)
                    Protocol.CURSOR_MOVE -> if (len >= 5) listener.onCursorMove(
                        (payload[0].toInt() and Protocol.CURSOR_VISIBLE) != 0, pb.getShort(1).toInt(), pb.getShort(3).toInt())
                    Protocol.CURSOR_SHAPE -> CursorImage.read(pb, len)?.let { listener.onCursorImage(it) }
                    Protocol.NOTICE -> listener.onNotice(String(payload, 0, len, Charsets.UTF_8))
                    Protocol.LOCK_STATE -> if (len >= 1) listener.onLockState(payload[0].toInt())
                    Protocol.ERROR -> {
                        val code = if (len > 0) payload[0].toInt() and 0xFF else 0
                        val text = if (len > 1) String(payload, 1, len - 1, Charsets.UTF_8) else "Error $code"
                        listener.onError(code, text)
                        closed = true
                    }
                }
            }
        } catch (e: IOException) {
            val changed = Tls.fingerprintChange(e)
            if (changed != null) {
                // Not a failure to retry: the user has to decide whether this is still their PC.
                closed = true
                listener.onFingerprintChanged(changed.seen)
            } else if (!closed) {
                reason = if (handshaking) HANDSHAKE_FAILED else e.message ?: e.javaClass.simpleName
            }
            Log.w(TAG, "connection ended: $e")
        } catch (e: RuntimeException) {
            // A bug in handling a message (the decoder refusing a buffer, say): end this session, not the whole app.
            Log.e(TAG, "connection ended by an internal error", e)
            endedByBug = true
            if (!closed) reason = "Internal error: ${e.message ?: e.javaClass.simpleName}"
        } finally {
            closed = true
            videoUdp?.close()
            try { rawSocket?.close() } catch (_: IOException) {}
            try { socket?.close() } catch (_: IOException) {}
            writer?.interrupt()
            listener.onClosed(this, reason)
        }
    }

    private fun openVideoUdp(offer: ByteBuffer, tcp: Socket) {
        videoUdp?.close()
        videoUdp = try {
            offer.position(0)
            VideoUdp(offer, tcp.inetAddress, tcp.localAddress, videoLock, assembler, ::onVideoFailure)
        } catch (e: IOException) {
            Log.w(TAG, "no video over UDP: $e") // the PC gets no answer and stays with TCP
            return
        } finally {
            offer.clear()
        }
        synchronized(videoLock) { assembler.startCounting() }
        videoUdp?.let { udp ->
            udp.start()
            send(Protocol.message(Protocol.VIDEO_PORT, 2) { it.putShort(udp.port.toShort()) })
        }
    }

    /** A bug in handling a frame, as for the reader thread: it ends this session, not the app. */
    private fun onVideoFailure(e: Exception) {
        Log.e(TAG, "video over UDP ended by an internal error", e)
        endedByBug = true
        Tls.hangUp(rawSocket)
    }

    private fun writeLoop(s: Socket) {
        try {
            val out = BufferedOutputStream(s.getOutputStream(), 16 shl 10)
            // Some ROMs (HarmonyOS) doze the Wi-Fi radio despite Wi-Fi locks; the router then holds
            // or drops packets for the tablet until it transmits. Sending a tiny heartbeat whenever
            // nothing else went out for 20 ms keeps the downlink flowing.
            val keepalive = Protocol.message(Protocol.KEEPALIVE, 0)
            while (!closed) {
                var last = queue.poll(20, TimeUnit.MILLISECONDS) ?: keepalive
                out.write(last)
                // Coalesce whatever else is already queued into the same flush.
                while (last !== bye) last = queue.poll()?.also { out.write(it) } ?: break
                out.flush()
                listener.onSent()
                if (last === bye) {
                    closed = true // before the hang-up, so the reader takes the end for the goodbye it is
                    Tls.hangUp(rawSocket)
                    return
                }
            }
        } catch (_: InterruptedException) {
        } catch (_: IOException) {
            try { s.close() } catch (_: IOException) {}
        }
    }
}
