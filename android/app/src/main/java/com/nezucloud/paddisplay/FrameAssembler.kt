// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import java.nio.ByteBuffer

/**
 * Puts the frames that come by UDP together again and says which pieces to ask for (the PC's half is frame_pieces.cpp, the format is
 * in docs/PROTOCOL.md, Video over UDP). Frames are given to [deliver] in order and only whole, as the decoder needs them. No socket
 * and no clock. The caller makes sure that only one thread is in here.
 */
class FrameAssembler(private val deliver: (frame: ByteArray, length: Int) -> Unit) {

    companion object {
        const val PIECE_HEADER_BYTES = 10
        const val PIECE_BYTES = 1350 - 8 - 16 - PIECE_HEADER_BYTES // a datagram without its number and tag
        const val MOST_REPORT_BYTES = 6 + 200 * 6
        private const val ALL_PIECES = 0xFFFF
        private const val FRAMES = 16 // the PC keeps as many
        private const val QUIET_US = 3_000L // nothing more comes by itself after this long, on a quick link
        private const val MOST_QUIET_US = 100_000L
        private const val LEAST_ANSWER_US = 5_000L
        private const val MOST_ANSWER_US = 500_000L
        private const val MOST_DOUBLINGS = 4
    }

    private class Asked {
        var times = 0
        var firstUs = 0L
        var lastUs = 0L
    }

    private class Frame {
        var bytes = ByteArray(0)
        var pieces = 0 // 0 = nothing of it has come yet
        var arrived = 0
        var length = 0
        var has = BooleanArray(0)
        var asked = emptyArray<Asked>()
        val askedForAll = Asked() // when nothing of it had come
        val isWhole get() = pieces > 0 && arrived == pieces

        fun clear() {
            pieces = 0
            arrived = 0
            length = 0
            has.fill(false)
            asked.forEach { it.times = 0 }
            askedForAll.times = 0
        }

        fun expect(count: Int) {
            pieces = count
            if (has.size >= count) return
            has = BooleanArray(count)
            asked = Array(count) { Asked() }
            bytes = ByteArray(count * PIECE_BYTES)
        }
    }

    private val frames = Array(FRAMES) { Frame() }
    private var epoch = 0
    private var next = 0L   // the frame the decoder gets next
    private var newest = -1L // the furthest place anything has come from
    private var newestPiece = -1
    private var lastArrivalUs = 0L
    private var answerUs = LEAST_ANSWER_US
    private var gapUs = 0L // between pieces of one frame: on a slow link they do not come in one burst
    private var listening = true

    /** Set when the PC should hear what is here even if nothing is missing. */
    var owesReport = false
        private set

    /** The PC sent its keys, and counts keyframes from here. */
    fun startCounting() {
        onKeyframe()
        epoch = 0
    }

    /** A keyframe came over TCP. The PC counts them too, so both know which frames no longer matter. */
    fun onKeyframe() {
        epoch = (epoch + 1) and 0xFFFF
        listening = true
        next = 0
        newest = -1
        newestPiece = -1
        frames.forEach { it.clear() }
    }

    /** The stream starts anew: what still comes belongs to the old one, until the next keyframe. */
    fun ignoreUntilKeyframe() {
        listening = false
    }

    val isWaiting get() = newest >= next

    fun onPiece(piece: ByteBuffer, nowUs: Long) {
        if (piece.remaining() < PIECE_HEADER_BYTES) return
        val from = piece.position()
        if (!listening || (piece.getShort(from).toInt() and 0xFFFF) != epoch) return
        val number = piece.getInt(from + 2).toLong() and 0xFFFFFFFFL
        val index = piece.getShort(from + 6).toInt() and 0xFFFF
        val count = piece.getShort(from + 8).toInt() and 0xFFFF
        if (count == 0 || number < next) { // it asks, or missed a report
            owesReport = true
            return
        }
        if (number >= next + FRAMES || index >= count) return
        val frame = frames[(number % FRAMES).toInt()]
        if (frame.pieces == 0) frame.expect(count)
        if (count != frame.pieces) return
        if (number == newest && index == newestPiece + 1) gapUs = maxOf((nowUs - lastArrivalUs).coerceAtMost(MOST_QUIET_US), gapUs * 7 / 8)
        lastArrivalUs = nowUs
        if (number > newest || (number == newest && index > newestPiece)) {
            newest = number
            newestPiece = index
        }
        if (frame.has[index]) {
            owesReport = true
            return
        }
        val length = piece.remaining() - PIECE_HEADER_BYTES
        if (index < count - 1 && length != PIECE_BYTES) return
        noteAnswer(frame.asked[index], nowUs)
        piece.position(from + PIECE_HEADER_BYTES)
        piece.get(frame.bytes, index * PIECE_BYTES, length)
        frame.has[index] = true
        frame.length += length
        frame.arrived++
        deliverWhole()
    }

    /** From the first time it was asked for: which of the questions this answers is not known, and too long is the safe mistake. */
    private fun noteAnswer(asked: Asked, nowUs: Long) {
        if (asked.times > 0) answerUs = (answerUs * 7 + (nowUs - asked.firstUs).coerceIn(LEAST_ANSWER_US, MOST_ANSWER_US)) / 8
    }

    private fun deliverWhole() {
        while (true) {
            val frame = frames[(next % FRAMES).toInt()]
            if (!frame.isWhole) return
            deliver(frame.bytes, frame.length)
            frame.clear()
            next++
            owesReport = true
        }
    }

    /** Writes a report into [out] if there is something to say, else nothing. */
    fun writeReport(out: ByteBuffer, nowUs: Long) {
        val start = out.position()
        out.putShort(epoch.toShort()).putInt(next.toInt())
        for (number in next..newest) {
            val frame = frames[(number % FRAMES).toInt()]
            if (frame.pieces == 0) {
                askFor(out, number, ALL_PIECES, frame.askedForAll, nowUs)
            } else for (index in 0 until lastDue(number, frame, nowUs)) {
                if (!frame.has[index]) askFor(out, number, index, frame.asked[index], nowUs)
            }
        }
        if (!owesReport && out.position() == start + 6) out.position(start)
        owesReport = false
    }

    /** Pieces come in order, so one that others have passed is lost. The last ones have nothing behind them: those are late after a while. */
    private fun lastDue(number: Long, frame: Frame, nowUs: Long) =
        if (number < newest || nowUs - lastArrivalUs >= maxOf(QUIET_US, gapUs * 4)) frame.pieces else minOf(newestPiece, frame.pieces)

    /** The answer can be lost too, but from then on it waits twice as long each time: more questions make a slow link slower still. */
    private fun askFor(out: ByteBuffer, number: Long, index: Int, asked: Asked, nowUs: Long) {
        val patienceUs = (answerUs * 3 / 2) shl (asked.times - 2).coerceIn(0, MOST_DOUBLINGS)
        val answerMayStillCome = asked.times > 0 && nowUs - asked.lastUs < patienceUs
        if (answerMayStillCome || out.remaining() < 6) return
        if (asked.times++ == 0) asked.firstUs = nowUs
        asked.lastUs = nowUs
        out.putInt(number.toInt()).putShort(index.toShort())
    }
}
