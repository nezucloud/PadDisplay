// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.graphics.Rect
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import java.nio.ByteBuffer
import java.nio.ByteOrder

@RunWith(RobolectricTestRunner::class)
class CursorImageTest {

    private fun payload(slot: Int = 3, width: Int = 2, height: Int = 1, pixels: ByteArray = ByteArray(0)): ByteBuffer =
        ByteBuffer.allocate(9 + pixels.size).order(ByteOrder.LITTLE_ENDIAN).apply {
            put(slot.toByte())
            putShort(width.toShort())
            putShort(height.toShort())
            putShort(1) // hot spot
            putShort(0)
            put(pixels)
        }

    private fun read(payload: ByteBuffer) = CursorImage.read(payload, payload.capacity())

    @Test
    fun `the PC's blue, green, red, alpha bytes become Android colours`() {
        val image = read(payload(pixels = byteArrayOf(1, 2, 3, 0xFF.toByte(), 4, 5, 6, 0)))!!
        assertArrayEquals(intArrayOf(0xFF030201.toInt(), 0x00060504), image.pixels)
        assertEquals(listOf(3, 2, 1, 1, 0), listOf(image.slot, image.width, image.height, image.hotX, image.hotY))
    }

    @Test
    fun `an image sent before comes without pixels`() {
        val image = read(payload())
        assertNotNull(image)
        assertNull(image!!.pixels)
    }

    @Test
    fun `an image that makes no sense is ignored`() {
        assertNull("slot", read(payload(slot = CursorImage.SLOTS)))
        assertNull("too few pixels", read(payload(pixels = ByteArray(4))))
        assertNull("too many pixels", read(payload(pixels = ByteArray(12))))
        assertNull("no width", read(payload(width = 0)))
        assertNull("a negative height", read(payload(height = -1)))
        assertNull("huge", read(payload(width = 30000)))
        assertNull("cut off", CursorImage.read(payload(), 8))
    }

    @Test
    fun `the hot spot lands on the point, whatever the scale`() {
        val image = CursorImage(0, 32, 32, hotX = 8, hotY = 16, pixels = null)
        assertEquals(Rect(92, 184, 124, 216), image.placedAt(100, 200, 1f, 1f))
        assertEquals(Rect(138, 276, 186, 324), image.placedAt(100, 200, 1.5f, 1.5f))
        assertEquals("partly off the edge", Rect(-8, -16, 24, 16), image.placedAt(0, 0, 1f, 1f))
    }
}
