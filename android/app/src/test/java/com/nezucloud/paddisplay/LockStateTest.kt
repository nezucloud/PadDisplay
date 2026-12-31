// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.os.Looper
import android.view.KeyEvent
import android.view.View
import android.view.ViewGroup
import android.widget.TextView
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.shadows.ShadowDialog

/** What the picture's screen does with the lock states the PC reports. */
@RunWith(RobolectricTestRunner::class)
class LockStateTest {

    private lateinit var activity: DisplayActivity

    @Before
    fun build() {
        activity = Robolectric.buildActivity(DisplayActivity::class.java).setup().windowFocusChanged(true).get() // the box opens only in front
    }

    private fun report(state: Int) {
        activity.onLockState(state)
        shadowOf(Looper.getMainLooper()).idle()
    }

    private fun views(root: View): List<View> = if (root is ViewGroup) listOf(root) + (0 until root.childCount).flatMap { views(root.getChildAt(it)) } else listOf(root)
    private fun hint() = views(activity.window.decorView).filterIsInstance<TextView>().single { it.hasOnClickListeners() && (it.text.isEmpty() || it.text.startsWith("PC locked.")) }
    private fun pressA() {
        val linuxCode = 30
        for (action in listOf(KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP))
            activity.dispatchKeyEvent(KeyEvent(0, 0, action, KeyEvent.KEYCODE_A, 0, 0, -1, linuxCode))
    }

    private fun boxIsOpen() = ShadowDialog.getLatestDialog()?.isShowing == true

    @Test
    fun `the clock is left free to be swiped away`() {
        report(Protocol.LOCK_CLOCK)
        assertFalse(boxIsOpen())
        assertTrue(hint().isShown)
    }

    @Test
    fun `the box opens by itself once the sign-in screen is up`() {
        report(Protocol.LOCK_CLOCK)
        report(Protocol.LOCK_SIGN_IN)
        assertTrue(boxIsOpen())
        assertFalse(hint().isShown)
    }

    @Test
    fun `the box opens at once for a clock on another screen`() {
        report(Protocol.LOCK_CLOCK_ELSEWHERE)
        assertTrue(boxIsOpen())
    }

    @Test
    fun `the hint opens the box for a picture that stays dark`() {
        report(Protocol.LOCK_CLOCK)
        hint().performClick()
        assertTrue(boxIsOpen())
    }

    @Test
    fun `the box does not take over a password being typed on a keyboard`() {
        report(Protocol.LOCK_CLOCK)
        pressA()
        report(Protocol.LOCK_SIGN_IN)
        activity.onWindowFocusChanged(true)
        assertFalse(boxIsOpen())
        hint().performClick()
        assertTrue(boxIsOpen())
    }

    @Test
    fun `nor when the lock screen moves to another screen meanwhile`() {
        report(Protocol.LOCK_CLOCK)
        pressA()
        report(Protocol.LOCK_CLOCK_ELSEWHERE)
        assertFalse(boxIsOpen())
        report(Protocol.LOCK_SIGN_IN)
        assertFalse(boxIsOpen())
        assertTrue(hint().isShown)
    }

    @Test
    fun `keys pressed before the lock do not keep the box away`() {
        pressA()
        report(Protocol.LOCK_CLOCK)
        report(Protocol.LOCK_SIGN_IN)
        assertTrue(boxIsOpen())
    }

    @Test
    fun `the next lock starts afresh`() {
        report(Protocol.LOCK_CLOCK)
        pressA()
        report(Protocol.LOCK_SIGN_IN)
        report(Protocol.LOCK_NONE)
        assertFalse(hint().isShown)
        report(Protocol.LOCK_CLOCK)
        report(Protocol.LOCK_SIGN_IN)
        assertTrue(boxIsOpen())
    }

    @Test
    fun `signing in takes everything away`() {
        report(Protocol.LOCK_CLOCK)
        report(Protocol.LOCK_SIGN_IN)
        report(Protocol.LOCK_NONE)
        assertFalse(boxIsOpen())
        assertFalse(hint().isShown)
    }
}
