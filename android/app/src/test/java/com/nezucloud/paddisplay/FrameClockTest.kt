// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

class FrameClockTest {

    private data class Report(val ptsUs: Long, val agoUs: Int, val decodeUs: Int, val displayUs: Int, val onScreen: Boolean)

    private val sent = mutableListOf<Report>()
    private var patchReports = 0

    private fun clock(canSeeScreen: Boolean = true) = FrameClock(canSeeScreen) { message ->
        val p = ByteBuffer.wrap(message, Protocol.HEADER_SIZE, message.size - Protocol.HEADER_SIZE).order(ByteOrder.LITTLE_ENDIAN)
        val report = Report(p.getLong(), p.getInt(), p.getInt(), p.getInt(), false)
        val flags = p.get().toInt()
        sent += report.copy(onScreen = flags and Protocol.SHOWN_ON_SCREEN != 0)
        if (flags and Protocol.SHOWN_PATCH != 0) patchReports++
    }

    private val ms = 1_000_000L

    @Test
    fun `a shown frame is reported with its own times`() {
        val clock = clock()
        clock.queued(5, 100 * ms)
        assertEquals("decode time", 7 * ms, clock.decoded(5, 107 * ms))
        clock.released(5, 107 * ms)
        clock.shown(5, 119 * ms, 121 * ms)
        assertEquals(listOf(Report(5, agoUs = 2000, decodeUs = 7000, displayUs = 12000, onScreen = true)), sent)
    }

    @Test
    fun `only some frames are reported`() {
        val clock = clock()
        for (i in 0 until 120L) { // one second at 120 fps
            clock.queued(i, i * 8 * ms)
            clock.decoded(i, i * 8 * ms + 1)
            clock.shown(i, i * 8 * ms + 2, i * 8 * ms + 2)
        }
        assertTrue("${sent.size} reports in a second", sent.size in 8..10)
    }

    @Test
    fun `a device that never says when a frame is shown is timed up to the hand-over`() {
        val clock = clock()
        for (i in 0 until 100L) {
            clock.queued(i, i * 200 * ms)
            clock.decoded(i, i * 200 * ms + 7 * ms)
            clock.released(i, i * 200 * ms + 7 * ms)
        }
        assertEquals("after 60 silent frames", 40, sent.size)
        assertEquals(Report(99, 0, 7000, 0, onScreen = false), sent.last())
    }

    @Test
    fun `a callback missing now and then does not mean it never comes`() {
        val clock = clock()
        for (i in 0 until 200L) {
            clock.queued(i, i * 200 * ms)
            clock.decoded(i, i * 200 * ms + 7 * ms)
            clock.released(i, i * 200 * ms + 7 * ms)
            if (i % 2 == 0L) clock.shown(i, i * 200 * ms + 12 * ms, i * 200 * ms + 12 * ms)
        }
        assertEquals(100, sent.size)
        assertTrue(sent.all { it.onScreen })
    }

    @Test
    fun `a frame drawn straight onto the panel is timed until it is drawn`() {
        val clock = clock(canSeeScreen = false)
        clock.queued(5, 100 * ms)
        clock.decoded(5, 106 * ms)
        assertEquals("drawing time", 3 * ms, clock.drawn(5, 109 * ms, 110 * ms))
        assertEquals(listOf(Report(5, 1000, 6000, 3000, false)), sent)
    }

    @Test
    fun `drawing is timed for every frame, not only the reported ones`() {
        val clock = clock(canSeeScreen = false)
        for (i in 0 until 5L) {
            clock.queued(i, i * 16 * ms)
            clock.decoded(i, (i * 16 + 6) * ms)
            assertEquals((i + 1) * ms, clock.drawn(i, (i * 16 + 7 + i) * ms, (i * 16 + 7 + i) * ms))
        }
        assertEquals(1, sent.size)
    }

    @Test
    fun `a frame that was not decoded has no drawing time`() {
        val clock = clock(canSeeScreen = false)
        clock.queued(5, 100 * ms)
        assertEquals(0, clock.drawn(5, 109 * ms, 110 * ms))
        assertEquals(0, clock.drawn(9, 109 * ms, 110 * ms))
    }

    @Test
    fun `a frame that was never decoded is not reported`() {
        val clock = clock()
        clock.queued(5, 100 * ms)
        clock.shown(5, 119 * ms, 121 * ms)
        assertEquals(emptyList<Report>(), sent)
    }

    @Test
    fun `behind the upscaler the screen cannot be seen`() {
        val clock = clock(canSeeScreen = false)
        clock.queued(5, 100 * ms)
        clock.decoded(5, 107 * ms)
        clock.shown(5, 108 * ms, 108 * ms) // the upscaler's texture, not the screen
        assertEquals(emptyList<Report>(), sent)
        clock.released(5, 108 * ms)
        assertEquals(false, sent.single().onScreen)
    }

    @Test
    fun `a patch is reported as one, whatever the frames do`() {
        val clock = clock(canSeeScreen = false)
        clock.queued(5, 100 * ms)
        clock.decoded(5, 106 * ms)
        clock.drawn(5, 109 * ms, 109 * ms)
        clock.patchDrawn(6, arrivedNs = 110 * ms, drawnNs = 112 * ms, nowNs = 113 * ms)
        assertEquals(Report(6, agoUs = 1000, decodeUs = 0, displayUs = 2000, onScreen = false), sent.last())
        assertEquals(1, patchReports)
    }

    @Test
    fun `a frame that is not known is not reported`() {
        val clock = clock()
        assertEquals(0, clock.decoded(9, 100 * ms))
        clock.shown(9, 100 * ms, 100 * ms)
        assertEquals(emptyList<Report>(), sent)
    }
}
