// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

/**
 * The chip makers' own switches for "show every frame at once, do not hold any back to reorder", by decoder name.
 * Android's KEY_LOW_LATENCY (API 30) is optional for a decoder, and Android 10 does not have it. These are the keys
 * Moonlight, the game streaming client, uses. A decoder ignores a key it does not know.
 */
object LowLatencyKeys {

    private val byMaker = mapOf(
        "qcom" to QUALCOMM,
        "qti" to QUALCOMM,
        "hisi" to mapOf( // HiSilicon Kirin (Huawei)
            "vendor.hisi-ext-low-latency-video-dec.video-scene-for-low-latency-req" to 1,
            "vendor.hisi-ext-low-latency-video-dec.video-scene-for-low-latency-rdy" to -1,
        ),
        "exynos" to mapOf("vendor.rtc-ext-dec-low-latency.enable" to 1), // Samsung
        "amlogic" to mapOf("vendor.low-latency.enable" to 1),
        "mtk" to mapOf("vdec-lowlatency" to 1), // MediaTek
    )

    // MediaTek's decoder waits for more input before it starts a picture, and leaves time between handing pictures over.
    private val withoutWaitsByMaker = mapOf(
        "mtk" to mapOf(
            "vendor.mtk.vdec.buffer.fetch.timeout.ms.value" to 0,
            "vendor.mtk.vdec.bq.guard.interval.time.value" to 0,
        ),
    )

    /**
     * [decoder] is a name such as "c2.qti.hevc.decoder" or "OMX.hisi.video.decoder.avc".
     * [withoutWaits] adds the keys that are not proven yet.
     */
    fun forDecoder(decoder: String, withoutWaits: Boolean = false): Map<String, Int> {
        val maker = decoder.lowercase().split('.').getOrElse(1) { "" }
        val proven = byMaker[maker].orEmpty()
        return if (withoutWaits) proven + withoutWaitsByMaker[maker].orEmpty() else proven
    }
}

private val QUALCOMM = mapOf( // Snapdragon
    "vendor.qti-ext-dec-low-latency.enable" to 1,
    "vendor.qti-ext-dec-picture-order.enable" to 1,
)
