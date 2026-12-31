// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.app.Activity
import android.os.Looper
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.widget.EditText
import android.widget.TextView
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.shadows.ShadowDialog
import java.time.Duration

@RunWith(RobolectricTestRunner::class)
class PasswordBoxTest {

    private val sent = ArrayList<String>()
    private var left = 0
    private lateinit var box: PasswordBox

    @Before
    fun build() {
        val activity = Robolectric.buildActivity(Activity::class.java).setup().get()
        activity.setTheme(android.R.style.Theme_DeviceDefault)
        val anchor = View(activity)
        activity.setContentView(anchor)
        box = PasswordBox(activity, anchor, { sent += it }, { left++ })
    }

    private fun views(root: View): List<View> = if (root is ViewGroup) listOf(root) + (0 until root.childCount).flatMap { views(root.getChildAt(it)) } else listOf(root)
    private fun shown() = views(ShadowDialog.getLatestDialog().window!!.decorView)
    private fun field() = shown().filterIsInstance<EditText>().single()
    private fun press(label: String) = shown().filterIsInstance<TextView>().first { it.text.toString() == label }.performClick()
    private fun texts() = shown().filterIsInstance<TextView>().filter { it.visibility == View.VISIBLE && it !is EditText }.map { it.text.toString() }
    private fun idle(ms: Long) = shadowOf(Looper.getMainLooper()).idleFor(Duration.ofMillis(ms))

    @Test
    fun `it starts closed`() {
        assertFalse(box.isOpen)
    }

    @Test
    fun `showing it takes the keys from the PC`() {
        box.show()
        assertTrue(box.isOpen)
    }

    @Test
    fun `showing it twice keeps one box`() {
        box.show()
        val first = ShadowDialog.getLatestDialog()
        box.show()
        assertTrue(first === ShadowDialog.getLatestDialog())
    }

    @Test
    fun `an empty password is not sent`() {
        box.show()
        press("Send")
        assertTrue(sent.isEmpty())
    }

    @Test
    fun `the typed password goes to the PC once`() {
        box.show()
        field().setText("secret")
        press("Send")
        assertEquals(listOf("secret"), sent)
    }

    @Test
    fun `no second send while the PC verifies`() {
        box.show()
        field().setText("secret")
        press("Send")
        assertFalse(field().isEnabled)
    }

    @Test
    fun `no unlock in time asks again and wipes the field`() {
        box.show()
        field().setText("wrong")
        press("Send")
        idle(8001)
        assertTrue(field().isEnabled)
        assertEquals("", field().text.toString())
        assertTrue(texts().any { it.startsWith("That didn't work") })
    }

    @Test
    fun `an unlock closes it and hands the keys back`() {
        box.show()
        field().setText("secret")
        press("Send")
        box.dismiss()
        idle(1)
        assertFalse(box.isOpen)
    }

    @Test
    fun `closing wipes what was typed`() {
        box.show()
        val typed = field()
        typed.setText("secret")
        box.dismiss()
        idle(1)
        assertEquals("", typed.text.toString())
    }

    @Test
    fun `sending is its only button`() {
        box.show()
        assertEquals(listOf("Send"), shown().filterIsInstance<TextView>().filter { it.isClickable && it !is EditText && it.isShown }.map { it.text.toString() })
    }

    @Test
    fun `a tap beside it does not close it`() {
        box.show()
        val outside = MotionEvent.obtain(0, 0, MotionEvent.ACTION_DOWN, -500f, -500f, 0)
        ShadowDialog.getLatestDialog().onTouchEvent(outside)
        ShadowDialog.getLatestDialog().onTouchEvent(MotionEvent.obtain(0, 1, MotionEvent.ACTION_UP, -500f, -500f, 0))
        idle(1)
        assertTrue(box.isOpen)
    }

    @Test
    fun `back leaves the PC instead of closing it`() {
        box.show()
        @Suppress("DEPRECATION")
        ShadowDialog.getLatestDialog().onBackPressed()
        idle(1)
        assertEquals(1, left)
        assertTrue(box.isOpen)
    }

    @Test
    fun `back still does not close it after a wrong password`() {
        box.show()
        field().setText("wrong")
        press("Send")
        idle(8001)
        @Suppress("DEPRECATION")
        ShadowDialog.getLatestDialog().onBackPressed()
        idle(1)
        assertTrue(box.isOpen)
    }

    private fun pressBack() {
        @Suppress("DEPRECATION")
        ShadowDialog.getLatestDialog().onBackPressed()
        idle(1)
    }

    @Test
    fun `back closes it while the PC shows its clock`() {
        box.lockState = Protocol.LOCK_CLOCK
        box.show()
        pressBack()
        assertFalse(box.isOpen)
        assertEquals(0, left)
    }

    @Test
    fun `the password is not blamed while the clock is still up`() {
        for (clock in listOf(Protocol.LOCK_CLOCK, Protocol.LOCK_CLOCK_ELSEWHERE)) {
            box.lockState = clock
            box.show()
            field().setText("right")
            press("Send")
            idle(8001)
            assertTrue(texts().any { it.startsWith("The PC still shows its lock screen") })
            assertFalse(texts().any { it.startsWith("That didn't work") })
            box.dismiss()
            idle(1)
        }
    }

    @Test
    fun `the wait for the unlock starts over when the password field comes up`() {
        box.lockState = Protocol.LOCK_CLOCK
        box.show()
        field().setText("secret")
        press("Send")
        idle(5000)
        box.lockState = Protocol.LOCK_SIGN_IN
        idle(5000)
        assertFalse("still waiting", field().isEnabled)
        idle(3001)
        assertTrue(texts().any { it.startsWith("That didn't work") })
    }

    @Test
    fun `a clock that comes back clears an unused box`() {
        box.show()
        box.dismissIfUnused()
        idle(1)
        assertFalse(box.isOpen)
    }

    @Test
    fun `a clock that comes back leaves a started password alone`() {
        box.show()
        field().setText("sec")
        box.dismissIfUnused()
        idle(1)
        assertTrue(box.isOpen)
    }

    @Test
    fun `dismissing a closed box does nothing`() {
        box.dismiss()
        assertFalse(box.isOpen)
    }
}
