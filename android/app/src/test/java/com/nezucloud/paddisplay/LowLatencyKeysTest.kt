// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class LowLatencyKeysTest {

    private fun keys(decoder: String) = LowLatencyKeys.forDecoder(decoder).keys

    @Test
    fun `each maker's decoder gets its own keys`() {
        for (decoder in listOf("c2.qti.hevc.decoder", "OMX.qcom.video.decoder.avc"))
            assertTrue(decoder, "vendor.qti-ext-dec-low-latency.enable" in keys(decoder))
        assertEquals(setOf("vdec-lowlatency"), keys("c2.mtk.avc.decoder"))
        assertEquals(setOf("vdec-lowlatency"), keys("OMX.MTK.VIDEO.DECODER.HEVC"))
        assertEquals(setOf("vendor.rtc-ext-dec-low-latency.enable"), keys("c2.exynos.hevc.decoder"))
        assertEquals(2, keys("OMX.hisi.video.decoder.avc").size)
    }

    @Test
    fun `the keys that are not proven yet are only given when asked for`() {
        val withoutWaits = LowLatencyKeys.forDecoder("c2.mtk.hevc.decoder", withoutWaits = true)
        assertEquals("the proven one stays", 1, withoutWaits["vdec-lowlatency"])
        assertEquals(3, withoutWaits.size)
        assertEquals(keys("c2.qti.hevc.decoder"), LowLatencyKeys.forDecoder("c2.qti.hevc.decoder", withoutWaits = true).keys)
    }

    @Test
    fun `an unknown decoder gets none`() {
        for (decoder in listOf("c2.android.avc.decoder", "something", "")) {
            assertEquals(decoder, emptySet<String>(), keys(decoder))
            assertEquals(decoder, emptySet<String>(), LowLatencyKeys.forDecoder(decoder, withoutWaits = true).keys)
        }
    }
}
