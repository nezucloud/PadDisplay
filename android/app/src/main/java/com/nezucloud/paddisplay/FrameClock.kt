// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

/**
 * Times frames on their way through this tablet (read from the network, decoded, shown) and reports some of them to the
 * PC, which knows when Windows drew them: together that is the real delay from the PC to this screen.
 *
 * Called from the reader, decoder and frame-rendered threads for every frame: no allocation except for a report.
 * [canSeeScreen] = the codec draws straight into the screen's surface, so its frame-rendered callback means "shown".
 */
class FrameClock(private val canSeeScreen: Boolean, private val send: (ByteArray) -> Unit) {

    private companion object {
        const val FRAMES = 64                  // far more than are ever between the network and the screen
        const val REPORT_EVERY_NS = 100_000_000L
        const val SILENT_AFTER = 60            // frames without a callback: this device never calls (seen on a Xiaomi with Android 16)
    }

    private val pts = LongArray(FRAMES) { Long.MIN_VALUE }
    private val queuedNs = LongArray(FRAMES)
    private val decodedNs = LongArray(FRAMES)
    private var next = 0
    private var lastReportNs = Long.MIN_VALUE / 2
    private var lastPatchReportNs = Long.MIN_VALUE / 2
    private var withoutCallback = 0

    /** The frame was read from the network and goes to the decoder. */
    @Synchronized
    fun queued(ptsUs: Long, nowNs: Long) {
        pts[next] = ptsUs
        queuedNs[next] = nowNs
        decodedNs[next] = 0
        next = (next + 1) % FRAMES
    }

    /** Returns how long the decoder took, or 0 for a frame that is not known. */
    @Synchronized
    fun decoded(ptsUs: Long, nowNs: Long): Long {
        val i = pts.indexOf(ptsUs)
        if (i < 0) return 0
        decodedNs[i] = nowNs
        return nowNs - queuedNs[i]
    }

    /** The frame was handed to the display. Where nothing ever says when it got there, the measurement ends here. */
    @Synchronized
    fun released(ptsUs: Long, nowNs: Long) {
        if (canSeeScreen && withoutCallback < SILENT_AFTER) withoutCallback++
        else report(ptsUs, nowNs, nowNs, false)
    }

    /** [InstantDisplay] has put the frame into the buffer the panel is showing. Returns how long that took, or 0 for a frame that is not known. */
    @Synchronized
    fun drawn(ptsUs: Long, drawnNs: Long, nowNs: Long): Long {
        report(ptsUs, drawnNs, nowNs, false)
        val i = pts.indexOf(ptsUs)
        return if (i < 0 || decodedNs[i] == 0L) 0 else drawnNs - decodedNs[i]
    }

    /** The same for a patch, which has no decoder to go through. */
    @Synchronized
    fun patchDrawn(ptsUs: Long, arrivedNs: Long, drawnNs: Long, nowNs: Long) {
        if (nowNs - lastPatchReportNs < REPORT_EVERY_NS) return
        lastPatchReportNs = nowNs
        send(Protocol.frameShown(ptsUs, micros(nowNs - drawnNs), 0, micros(drawnNs - arrivedNs), Protocol.SHOWN_PATCH))
    }

    /** The frame is on the screen since [shownNs] ([System.nanoTime]'s clock); the callback itself comes later. */
    @Synchronized
    fun shown(ptsUs: Long, shownNs: Long, nowNs: Long) {
        if (!canSeeScreen) return
        withoutCallback = 0
        report(ptsUs, shownNs, nowNs, true)
    }

    private fun report(ptsUs: Long, shownNs: Long, nowNs: Long, onScreen: Boolean) {
        if (nowNs - lastReportNs < REPORT_EVERY_NS) return
        val i = pts.indexOf(ptsUs)
        if (i < 0 || decodedNs[i] == 0L) return
        lastReportNs = nowNs
        send(Protocol.frameShown(ptsUs, micros(nowNs - shownNs), micros(decodedNs[i] - queuedNs[i]), micros(shownNs - decodedNs[i]),
            if (onScreen) Protocol.SHOWN_ON_SCREEN else 0))
    }

    private fun micros(ns: Long) = (ns / 1000).coerceIn(0, Int.MAX_VALUE.toLong()).toInt()
}
