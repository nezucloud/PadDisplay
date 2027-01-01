// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.app.AlertDialog
import android.content.ComponentName
import android.content.Context
import android.provider.Settings
import android.view.View
import android.view.ViewGroup
import android.widget.TextView
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.shadows.ShadowAlertDialog
import org.robolectric.shadows.ShadowDialog
import org.robolectric.shadows.ShadowLooper

/** The keyboard service sees every key: nobody gets to it, and it is not used, without an explanation and a yes. */
@RunWith(RobolectricTestRunner::class)
class ShortcutConsentTest {

    private val app = RuntimeEnvironment.getApplication()
    private val agreed get() = ShortcutConsent.isGiven(app.getSharedPreferences("settings", Context.MODE_PRIVATE))

    private fun openApp(): MainActivity = Robolectric.buildActivity(MainActivity::class.java).setup().get()

    private fun switchServiceOn() {
        Settings.Secure.putString(
            app.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES,
            ComponentName(app, ShortcutService::class.java).flattenToString()
        )
    }

    private fun views(view: View): List<TextView> = when (view) {
        is ViewGroup -> (0 until view.childCount).flatMap { views(view.getChildAt(it)) }
        is TextView -> listOf(view)
        else -> emptyList()
    }

    private fun MainActivity.tapSettingsButton() {
        views(window.decorView).single { it.text.toString() == "Open accessibility settings" }.performClick()
        ShadowLooper.idleMainLooper()
    }

    private fun MainActivity.shows(text: String) = views(window.decorView).any { it.text.toString() == text }

    private fun MainActivity.openedScreen() = shadowOf(this).nextStartedActivity?.action

    private fun openQuestion(): AlertDialog? = ShadowAlertDialog.getLatestAlertDialog()?.takeIf { it.isShowing }

    private fun answer(button: Int) {
        openQuestion()!!.getButton(button).performClick()
        ShadowLooper.idleMainLooper()
    }

    @Test
    fun `the button explains first and opens nothing yet`() {
        val activity = openApp()
        activity.tapSettingsButton()
        val text = shadowOf(openQuestion()).message.toString()
        assertTrue(text.contains("every key you press"))
        assertTrue(text.contains("accessibility service"))
        assertNull(activity.openedScreen())
    }

    @Test
    fun `agreeing opens the settings and is remembered`() {
        val activity = openApp()
        activity.tapSettingsButton()
        answer(AlertDialog.BUTTON_POSITIVE)
        assertTrue(agreed)
        assertEquals(Settings.ACTION_ACCESSIBILITY_SETTINGS, activity.openedScreen())
        activity.tapSettingsButton()
        assertNull(openQuestion())
        assertEquals(Settings.ACTION_ACCESSIBILITY_SETTINGS, activity.openedScreen())
    }

    @Test
    fun `declining opens nothing and the button asks again`() {
        val activity = openApp()
        activity.tapSettingsButton()
        answer(AlertDialog.BUTTON_NEGATIVE)
        assertFalse(agreed)
        assertNull(activity.openedScreen())
        activity.tapSettingsButton()
        assertTrue(openQuestion() != null)
    }

    @Test
    fun `leaving the question with Back is not a yes`() {
        val activity = openApp()
        activity.tapSettingsButton()
        openQuestion()!!.cancel()
        ShadowLooper.idleMainLooper()
        assertFalse(agreed)
        assertNull(activity.openedScreen())
    }

    @Test
    fun `a service switched on without the explanation is explained at the next start`() {
        switchServiceOn()
        val activity = openApp()
        assertTrue(activity.shows("Keyboard service is on, but not used until you agree to it"))
        answer(AlertDialog.BUTTON_POSITIVE)
        assertTrue(agreed)
        assertTrue(activity.shows("Keyboard service is on"))
        assertNull(activity.openedScreen()) // it is on already
    }

    @Test
    fun `who declined is not asked again at the next start`() {
        switchServiceOn()
        openApp()
        answer(AlertDialog.BUTTON_NEGATIVE)
        openApp()
        assertNull(openQuestion())
    }

    @Test
    fun `coming back to the open question does not ask twice`() {
        switchServiceOn()
        val controller = Robolectric.buildActivity(MainActivity::class.java).setup()
        controller.pause().resume()
        assertEquals(1, ShadowDialog.getShownDialogs().size)
    }

    @Test
    fun `nobody is asked while the service is off`() {
        openApp()
        assertNull(openQuestion())
    }
}
