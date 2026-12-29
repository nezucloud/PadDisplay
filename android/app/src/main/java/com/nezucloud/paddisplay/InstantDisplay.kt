// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.content.Context
import android.util.Log
import android.view.Surface

/**
 * Shows decoded frames by drawing them into the buffer the panel is showing, instead of queueing them for Android's compositor
 * (instant_display.h says why and what it costs). The decoder draws into [inputSurface] and must stamp each frame with its pts.
 * [hints]: spend power to draw sooner (the GPU and the drawing thread stay awake); null = do not.
 * It upscales too, so it takes [Upscaler]'s place. Throws from the constructor if this device cannot do it.
 */
class InstantDisplay(
    context: Context, screen: Surface, width: Int, height: Int, rotation: Int, refreshHz: Int, sharpUpscale: Boolean,
    private val clock: FrameClock, private val hints: WorkHints?,
) {
    private companion object {
        const val DRAW_TARGET_NS = 2_000_000L // less than it takes, so Android keeps trying
    }

    private val lock = Any()
    private var handle: Long
    val inputSurface: Surface

    init {
        System.loadLibrary("paddisplay")
        handle = create(screen, width, height, rotation, refreshHz, if (sharpUpscale) Upscaler.gsrShader(context) else null, hints != null)
        check(handle != 0L) { "this device cannot draw into the shown buffer" }
        inputSurface = decoderSurface(handle)
    }

    fun setView(width: Int, height: Int, rotation: Int) = withHandle { setView(it, width, height, rotation) }

    /** Network thread: a frame is on its way through the decoder. */
    fun expectFrame() = withHandle { expectFrame(it) }

    /** Network thread: a stream begins, perhaps another connection's. Nothing of the last one may stay on the screen. */
    fun restart() = withHandle { restart(it) }

    /** Network thread: the payload of a Patch or Move message, drawn over the picture at once. */
    fun addPatch(payload: ByteArray, length: Int, isMove: Boolean) = withHandle { addPatch(it, payload, length, isMove) }

    /** After the decoder let go of [inputSurface], before the screen's surface is destroyed. */
    fun release() {
        inputSurface.release()
        val ended = synchronized(lock) { handle.also { handle = 0 } }
        if (ended != 0L) destroy(ended)
        hint?.close()
        hint = null
        Log.i("PadInstant", "released")
    }

    private var hint: WorkHints.Hint? = null // drawing thread, and release() once that has ended
    private var askedForHint = false

    @Suppress("unused") // from the native drawing thread
    private fun onDrawn(ptsUs: Long, drawnNs: Long) {
        val tookNs = clock.drawn(ptsUs, drawnNs, System.nanoTime())
        if (!askedForHint) {
            askedForHint = true
            hint = hints?.forThisThread(DRAW_TARGET_NS)
        }
        hint?.took(tookNs)
    }

    @Suppress("unused") // from the native drawing thread
    private fun onPatchDrawn(ptsUs: Long, arrivedNs: Long, drawnNs: Long) = clock.patchDrawn(ptsUs, arrivedNs, drawnNs, System.nanoTime())

    private inline fun withHandle(use: (Long) -> Unit) = synchronized(lock) { if (handle != 0L) use(handle) }

    private external fun create(screen: Surface, width: Int, height: Int, rotation: Int, refreshHz: Int, upscaleShader: String?, stayReady: Boolean): Long
    private external fun decoderSurface(handle: Long): Surface
    private external fun setView(handle: Long, width: Int, height: Int, rotation: Int)
    private external fun expectFrame(handle: Long)
    private external fun restart(handle: Long)
    private external fun addPatch(handle: Long, payload: ByteArray, length: Int, isMove: Boolean)
    private external fun destroy(handle: Long)
}
