// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.Random

class FrameAssemblerTest {
    private val delivered = mutableListOf<ByteArray>()
    private val assembler = FrameAssembler { frame, length -> delivered += frame.copyOf(length) }.apply { startCounting() }
    private var nowUs = 1_000_000L

    private class Report(val epoch: Int, val next: Int, val missing: List<Pair<Int, Int>>)

    private fun report(): Report? {
        val out = ByteBuffer.allocate(FrameAssembler.MOST_REPORT_BYTES).order(ByteOrder.LITTLE_ENDIAN)
        assembler.writeReport(out, nowUs)
        out.flip()
        if (!out.hasRemaining()) return null
        return Report(out.short.toInt() and 0xFFFF, out.int, List(out.remaining() / 6) { out.int to (out.short.toInt() and 0xFFFF) })
    }

    private fun frame(seed: Int, length: Int) = ByteArray(length).also { Random(seed.toLong()).nextBytes(it) }

    private fun pieces(length: Int) = (length + FrameAssembler.PIECE_BYTES - 1) / FrameAssembler.PIECE_BYTES

    private fun send(number: Int, piece: Int, frame: ByteArray, epoch: Int = 0) {
        val from = piece * FrameAssembler.PIECE_BYTES
        val length = minOf(FrameAssembler.PIECE_BYTES, frame.size - from)
        val datagram = ByteBuffer.allocate(FrameAssembler.PIECE_HEADER_BYTES + length).order(ByteOrder.LITTLE_ENDIAN)
        datagram.putShort(epoch.toShort()).putInt(number).putShort(piece.toShort()).putShort(pieces(frame.size).toShort())
        datagram.put(frame, from, length).flip()
        assembler.onPiece(datagram, nowUs)
    }

    @Test fun `a frame is delivered once whole, whatever the order of its pieces`() {
        val frame = frame(1, 3000)
        send(0, 2, frame)
        send(0, 0, frame)
        assertEquals(0, delivered.size)
        send(0, 1, frame)
        assertArrayEquals(frame, delivered.single())
        assertEquals(1, report()!!.next)
        assertNull(report())
    }

    @Test fun `a piece that others passed is asked for at once, and not again before an answer can be there`() {
        val frame = frame(1, 6000)
        send(0, 0, frame)
        send(0, 2, frame)
        assertEquals(listOf(0 to 1), report()!!.missing)
        nowUs += 4_000 // by now the frame's end is late too
        assertEquals(listOf(0 to 3, 0 to 4), report()!!.missing)
        nowUs += 4_000
        assertEquals(listOf(0 to 1), report()!!.missing)
    }

    @Test fun `on a slow link nothing is asked for that is only late`() {
        val frame = frame(1, 40_000)
        for (piece in 0 until pieces(frame.size)) {
            send(0, piece, frame)
            repeat(4) {
                nowUs += 1_075 // 1300 bytes in 4.3 ms are 2.5 Mbps
                if (piece > 0 && delivered.isEmpty()) assertNull(report())
            }
        }
        assertEquals(1, delivered.size)
    }

    @Test fun `from the second on each further question for a piece waits twice as long`() {
        val frame = frame(1, 4000)
        send(0, 0, frame)
        send(0, 2, frame)
        val askedAt = mutableListOf<Long>()
        repeat(2_000) {
            if (report()?.missing?.contains(0 to 1) == true) askedAt += nowUs
            nowUs += 100
        }
        val waits = askedAt.zipWithNext { a, b -> b - a }.drop(1)
        assertTrue("$waits", waits.size >= 3 && waits.zipWithNext().all { (a, b) -> b >= a * 2 - 200 })
    }

    @Test fun `a frame of which nothing came is asked for as a whole, and those behind it wait`() {
        send(1, 0, frame(2, 100))
        assertEquals(listOf(0 to 0xFFFF), report()!!.missing)
        assertEquals(0, delivered.size)
        send(0, 0, frame(1, 100))
        assertEquals(2, delivered.size)
        assertArrayEquals(frame(1, 100), delivered[0])
        assertFalse(assembler.isWaiting)
    }

    @Test fun `a repeated piece means the PC missed the report`() {
        send(0, 0, frame(1, 100))
        report()
        send(0, 0, frame(1, 100))
        assertEquals(1, report()!!.next)
        assertEquals(1, delivered.size)
    }

    @Test fun `after a keyframe frames from before it are ignored`() {
        send(0, 0, frame(1, 3000))
        assembler.onKeyframe()
        send(0, 1, frame(1, 3000))
        send(0, 0, frame(3, 100), epoch = 1)
        assertArrayEquals(frame(3, 100), delivered.single())
        assertEquals(1, report()!!.epoch)
    }

    @Test fun `nothing of an old stream reaches a new decoder`() {
        assembler.ignoreUntilKeyframe()
        send(0, 0, frame(1, 100))
        assertEquals(0, delivered.size)
        assembler.onKeyframe()
        send(0, 0, frame(2, 100), epoch = 1)
        assertEquals(1, delivered.size)
    }

    @Test fun `every frame arrives whole and in order over a link that loses, swaps and repeats`() {
        val random = Random(7)
        val frames = List(200) { frame(it, 1 + random.nextInt(20_000)) }
        val onTheWay = ArrayDeque<Pair<Int, Int>>()
        var sent = 0
        var steps = 0
        while (delivered.size < frames.size && ++steps < 100_000) {
            if (onTheWay.isEmpty() && sent < frames.size && sent < delivered.size + 5) {
                repeat(pieces(frames[sent].size)) { onTheWay += sent to it }
                sent++
            }
            nowUs += 200
            onTheWay.removeFirstOrNull()?.let { (number, piece) ->
                when (random.nextInt(20)) {
                    0, 1 -> Unit // lost
                    2 -> onTheWay.addLast(number to piece) // late
                    3 -> repeat(2) { send(number, piece, frames[number]) }
                    else -> send(number, piece, frames[number])
                }
            }
            for ((number, piece) in report()?.missing ?: emptyList()) {
                if (piece == 0xFFFF) repeat(pieces(frames[number].size)) { onTheWay += number to it } else onTheWay += number to piece
            }
            // The PC repeats the last piece when it hears nothing.
            if (steps % 100 == 0 && sent > delivered.size) onTheWay += (sent - 1) to (pieces(frames[sent - 1].size) - 1)
        }
        assertEquals(frames.size, delivered.size)
        assertTrue(frames.indices.all { frames[it].contentEquals(delivered[it]) })
    }

    private fun assertNull(report: Report?) = assertTrue("nothing to say", report == null)
}
