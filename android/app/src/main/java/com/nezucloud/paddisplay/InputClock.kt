// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import java.util.concurrent.atomic.AtomicLong

/**
 * Times touch, mouse, pen, key and controller input on its way out of this tablet: from the moment Android read it from the hardware
 * until it is written to the network. Input the PC is not told about counts until the next write, so single slow ones mean little. All times are [System.nanoTime]'s, which is also the clock of input events.
 */
class InputClock {

    private companion object {
        const val NOTHING = Long.MIN_VALUE
        const val SAMPLES = 512 // more than fit into the second between two reports: the writer sends what came together at once
    }

    private val waitingSince = AtomicLong(NOTHING) // the oldest input that is not written yet
    private val tookNs = LongArray(SAMPLES)
    private var count = 0

    /** UI thread, before the event is handled. */
    fun happened(eventNs: Long) {
        waitingSince.compareAndSet(NOTHING, eventNs)
    }

    /** Writer thread, after everything queued has gone out. */
    fun written(nowNs: Long) {
        if (waitingSince.get() == NOTHING) return // most writes are acks: they cost no more than this
        val since = waitingSince.getAndSet(NOTHING)
        synchronized(tookNs) { if (count < SAMPLES) tookNs[count++] = nowNs - since }
    }

    /** The middle and the slowest twentieth since the last call, in milliseconds. Null if there was no input. */
    fun takeReport(): Pair<Float, Float>? = synchronized(tookNs) {
        if (count == 0) return null
        tookNs.sort(0, count)
        val report = tookNs[count / 2] / 1e6f to tookNs[count * 95 / 100] / 1e6f
        count = 0
        report
    }
}
