// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class InputClockTest {

    private val clock = InputClock()
    private val ms = 1_000_000L

    private fun input(atMs: Long, writtenAtMs: Long) {
        clock.happened(atMs * ms)
        clock.written(writtenAtMs * ms)
    }

    @Test
    fun `input is timed until it is written`() {
        input(100, 103)
        assertEquals(3f to 3f, clock.takeReport())
    }

    @Test
    fun `input that goes out together counts from the oldest`() {
        clock.happened(100 * ms)
        clock.happened(104 * ms)
        clock.written(105 * ms)
        assertEquals(5f to 5f, clock.takeReport())
    }

    @Test
    fun `other messages do not count`() {
        input(100, 103)
        for (atMs in 150L until 160L) clock.written(atMs * ms)
        assertEquals(3f to 3f, clock.takeReport())
    }

    @Test
    fun `the middle and the slow ones are told apart, whatever their order`() {
        for (i in 0 until 90L) input(i * 100, i * 100 + 2)
        for (i in 90 until 100L) input(i * 100, i * 100 + 30)
        for (i in 100 until 110L) input(i * 100, i * 100 + 2)
        assertEquals(2f to 30f, clock.takeReport())
    }

    @Test
    fun `each report starts anew`() {
        assertNull(clock.takeReport())
        input(100, 103)
        clock.takeReport()
        assertNull(clock.takeReport())
        input(200, 204)
        assertEquals(4f to 4f, clock.takeReport())
    }

    @Test
    fun `more input than there is room for is left out`() {
        for (i in 0 until 2000L) input(i * 100, i * 100 + 1)
        assertEquals(1f to 1f, clock.takeReport())
    }
}
