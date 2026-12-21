// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.junit.Assert.assertEquals
import org.junit.Test

class DisplayModesTest {
    @Test
    fun `stream size follows the setting even before the screen rotates`() {
        for ((w, h) in listOf(2560 to 1600, 1600 to 2560)) {
            assertEquals(2560 to 1600, DisplayModes.streamSize(w, h, portrait = false))
            assertEquals(1600 to 2560, DisplayModes.streamSize(w, h, portrait = true))
        }
    }
}
