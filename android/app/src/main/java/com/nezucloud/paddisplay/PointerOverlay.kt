// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.graphics.Bitmap
import android.graphics.PixelFormat
import android.graphics.Rect
import android.os.Handler
import android.os.HandlerThread
import android.os.Process
import android.util.Log
import android.view.PointerIcon
import android.view.Surface
import android.view.SurfaceControl
import android.view.SurfaceView
import java.nio.ByteBuffer
import kotlin.math.roundToInt

/** One image of the PC's mouse pointer. [pixels] (ARGB) is null when the PC knows this tablet has the image in [slot] already. */
class CursorImage(val slot: Int, val width: Int, val height: Int, val hotX: Int, val hotY: Int, val pixels: IntArray?) {

    companion object {
        const val SLOTS = 32
        private const val FIELDS = 9
        private const val MAX_SIDE = 512 // Windows' largest pointer is 256

        /** The payload of a CURSOR_SHAPE message, or null when it makes no sense. */
        fun read(payload: ByteBuffer, length: Int): CursorImage? {
            if (length < FIELDS) return null
            val slot = payload.get(0).toInt() and 0xFF
            val width = payload.getShort(1).toInt()
            val height = payload.getShort(3).toInt()
            if (slot >= SLOTS || width !in 1..MAX_SIDE || height !in 1..MAX_SIDE) return null
            val pixelBytes = length - FIELDS
            if (pixelBytes != 0 && pixelBytes != width * height * 4) return null
            // B, G, R, A bytes are an ARGB int in little-endian order.
            val pixels = if (pixelBytes == 0) null else IntArray(width * height) { payload.getInt(FIELDS + it * 4) }
            return CursorImage(slot, width, height, payload.getShort(5).toInt(), payload.getShort(7).toInt(), pixels)
        }
    }

    /** Where the image goes on the view when it points at [x], [y] of the picture. */
    fun placedAt(x: Int, y: Int, scaleX: Float, scaleY: Float): Rect {
        val left = ((x - hotX) * scaleX).roundToInt()
        val top = ((y - hotY) * scaleY).roundToInt()
        return Rect(left, top, left + (width * scaleX).roundToInt().coerceAtLeast(1), top + (height * scaleY).roundToInt().coerceAtLeast(1))
    }
}

/**
 * Draws the PC's mouse pointer on top of the picture, in layers of its own that Android's compositor moves: a move does not wait for a
 * video frame to be encoded and decoded, nor for this app's UI thread. Where the mouse is connected to this tablet, Android's own
 * pointer takes the PC's shape instead and follows the hand without any network in between.
 *
 * The network thread only leaves the newest state here; everything that talks to the compositor happens on the `pd-pointer` thread.
 */
class PointerOverlay(private val view: SurfaceView) {

    companion object {
        private const val TAG = "PadPointer"
        // This long after the tablet's own mouse last moved, the pointer is shown where the PC says it is: the PC may have moved it.
        private const val MOUSE_IDLE_MS = 500L

        /** Whether this device can put a layer on top of [view] (its surface must exist). Asked before the PC leaves the pointer out. */
        fun isSupported(view: SurfaceView): Boolean = try {
            SurfaceControl.Builder().setName("pd-pointer-test").setParent(view.surfaceControl).setBufferSize(1, 1).build().release()
            true
        } catch (e: RuntimeException) {
            Log.w(TAG, "no pointer layer on this device, the PC draws it into the picture: $e")
            false
        }
    }

    /** A pointer image and, once shown, the layer that holds it: switching between images is then one atomic step. */
    private class Shape(val image: CursorImage, pixels: IntArray) {
        val bitmap: Bitmap = Bitmap.createBitmap(pixels, image.width, image.height, Bitmap.Config.ARGB_8888)
        private val whole = Rect(0, 0, image.width, image.height)
        private var control: SurfaceControl? = null
        private var surface: Surface? = null

        fun layerOn(parent: SurfaceControl): SurfaceControl = control ?: SurfaceControl.Builder().setName("pd-pointer").setParent(parent)
            .setBufferSize(image.width, image.height).setFormat(PixelFormat.TRANSLUCENT).build().also {
                control = it
                val s = Surface(it)
                surface = s
                val canvas = s.lockCanvas(null)
                canvas.drawColor(0, android.graphics.PorterDuff.Mode.CLEAR)
                canvas.drawBitmap(bitmap, 0f, 0f, null)
                s.unlockCanvasAndPost(canvas)
            }

        @Suppress("DEPRECATION") // its replacements need API 33
        fun place(transaction: SurfaceControl.Transaction, x: Int, y: Int, scaleX: Float, scaleY: Float) {
            control?.let { transaction.setGeometry(it, whole, image.placedAt(x, y, scaleX, scaleY), Surface.ROTATION_0) }
        }

        fun setShown(transaction: SurfaceControl.Transaction, shown: Boolean) {
            control?.let { transaction.setLayer(it, 1).setVisibility(it, shown) }
        }

        fun releaseLayer() {
            control?.let {
                try { SurfaceControl.Transaction().reparent(it, null).apply() } catch (_: RuntimeException) {}
                it.release()
            }
            surface?.release()
            control = null
            surface = null
        }
    }

    private val thread = HandlerThread("pd-pointer", Process.THREAD_PRIORITY_URGENT_DISPLAY).apply { start() }
    private val handler = Handler(thread.looper)

    // The newest the PC said, left by the network thread.
    private val lock = Any()
    private var visible = false
    private var x = 0
    private var y = 0
    private var drawPosted = false

    // pd-pointer thread only.
    private val shapes = arrayOfNulls<Shape>(CursorImage.SLOTS)
    private var shape: Shape? = null
    private var shown: Shape? = null
    private var parent: SurfaceControl? = null
    private var scaleX = 1f
    private var scaleY = 1f
    private val transaction = SurfaceControl.Transaction()
    private val draw = Runnable { drawNewest() }

    @Volatile private var mouseIsHere = false // the tablet's own mouse moves the pointer: Android draws it
    private val mouseWentIdle = Runnable {
        mouseIsHere = false
        drawNewest()
        updateIcon()
    }

    /** The surface exists (again): UI thread. */
    fun attach() {
        val control = view.surfaceControl
        handler.post {
            parent = control
            drawNewest()
        }
    }

    /** The surface is going away: UI thread. */
    fun detach() {
        handler.post {
            parent = null
            shown = null
            shapes.forEach { it?.releaseLayer() }
        }
    }

    fun setSizes(videoW: Int, videoH: Int, viewW: Int, viewH: Int) {
        if (videoW <= 0 || videoH <= 0 || viewW <= 0 || viewH <= 0) return
        handler.post {
            scaleX = viewW.toFloat() / videoW
            scaleY = viewH.toFloat() / videoH
            drawNewest()
        }
    }

    /** Network thread. */
    fun setImage(image: CursorImage) {
        handler.post {
            if (image.pixels != null) {
                shapes[image.slot]?.let {
                    if (shown === it) shown = null
                    it.releaseLayer()
                }
                shapes[image.slot] = Shape(image, image.pixels)
            }
            shape = shapes[image.slot]
            drawNewest()
            if (mouseIsHere) updateIcon()
        }
    }

    /** Network thread, up to twice per refresh: the newest place wins. */
    fun move(visible: Boolean, x: Int, y: Int) {
        val visibilityChanged: Boolean
        synchronized(lock) {
            visibilityChanged = visible != this.visible
            this.visible = visible
            this.x = x
            this.y = y
            if (!drawPosted) {
                drawPosted = true
                handler.post(draw)
            }
        }
        if (visibilityChanged && mouseIsHere) handler.post { updateIcon() }
    }

    /** The link is gone: what it said about the pointer no longer holds. */
    fun hide() = move(false, 0, 0)

    /** The tablet's own mouse pointed at the picture: UI thread, for every move. */
    fun onTabletMouse() {
        handler.removeCallbacks(mouseWentIdle)
        handler.postDelayed(mouseWentIdle, MOUSE_IDLE_MS)
        if (mouseIsHere) return
        mouseIsHere = true
        handler.post {
            drawNewest()
            updateIcon()
        }
    }

    fun release() {
        detach()
        thread.quitSafely()
    }

    private fun drawNewest() {
        val visible: Boolean
        val x: Int
        val y: Int
        synchronized(lock) {
            drawPosted = false
            visible = this.visible
            x = this.x
            y = this.y
        }
        val parent = parent ?: return
        val wanted = if (visible && !mouseIsHere) shape else null
        if (wanted == null && shown == null) return
        try {
            wanted?.layerOn(parent)
            wanted?.place(transaction, x, y, scaleX, scaleY)
            if (wanted !== shown) {
                shown?.setShown(transaction, false)
                wanted?.setShown(transaction, true)
            }
            transaction.apply()
            shown = wanted
        } catch (e: RuntimeException) {
            // The surface went away under it: attach brings a new one.
            Log.w(TAG, "pointer not drawn: $e")
        }
    }

    // pd-pointer thread. Android's pointer over the picture: the PC's while the tablet's mouse moves it, else none.
    private fun updateIcon() {
        val image = synchronized(lock) { visible }.let { if (it && mouseIsHere) shape else null }
        val icon = image?.let { iconOf(it) }
        view.post { view.pointerIcon = icon ?: PointerIcon.getSystemIcon(view.context, PointerIcon.TYPE_NULL) }
    }

    private fun iconOf(shape: Shape): PointerIcon {
        val place = shape.image.placedAt(0, 0, scaleX, scaleY)
        val scaled = Bitmap.createScaledBitmap(shape.bitmap, place.width(), place.height(), true)
        return PointerIcon.create(scaled, (-place.left).toFloat().coerceIn(0f, place.width() - 1f), (-place.top).toFloat().coerceIn(0f, place.height() - 1f))
    }
}
