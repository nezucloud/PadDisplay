// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.app.AlertDialog
import android.content.Context
import android.content.Intent
import android.content.SharedPreferences
import android.content.pm.ApplicationInfo
import android.os.Looper
import android.provider.Settings
import android.view.View
import android.view.ViewGroup
import android.widget.TextView
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf
import org.robolectric.android.controller.ActivityController
import org.robolectric.shadows.ShadowDialog
import org.robolectric.shadows.ShadowToast

/**
 * The connect screen's update alerts, driven the way a user meets them: a feed served on this machine (a debug build's test
 * feed), the dialogs Android would show, and the buttons in them.
 */
@RunWith(RobolectricTestRunner::class)
class UpdateScreensTest {

    private val app = RuntimeEnvironment.getApplication()
    private val prefs: SharedPreferences = app.getSharedPreferences("settings", Context.MODE_PRIVATE)
    private val server = TestHttpServer()
    private val feedUrl = "${server.url}/latest.json"
    private var screen: ActivityController<MainActivity>? = null

    @Before
    fun startAsDebugBuild() {
        prefs.edit().clear().commit()
        app.applicationInfo.flags = app.applicationInfo.flags or ApplicationInfo.FLAG_DEBUGGABLE // the test feed is debug only
        shadowOf(app.packageManager).setCanRequestPackageInstalls(false)
    }

    @After
    fun stop() {
        screen?.pause()?.stop()?.destroy()
        server.close()
    }

    private fun feed(tag: String, pageUrl: String = "https://github.com/nezucloud/PadDisplay/releases/tag/$tag", withApk: Boolean = false): String {
        val apk = if (!withApk) "" else
            """{"name": "PadDisplay.apk", "browser_download_url": "${server.url}/PadDisplay.apk", "size": 1000, "digest": "sha256:${"a".repeat(64)}"}"""
        return """{"tag_name": "$tag", "name": "Next", "html_url": "$pageUrl", "draft": false, "prerelease": false, "assets": [$apk]}"""
    }

    /** Opens the connect screen with the test feed; it checks at once. */
    private fun open(): MainActivity {
        val intent = Intent(app, MainActivity::class.java).putExtra("updateFeed", feedUrl)
        return Robolectric.buildActivity(MainActivity::class.java, intent).setup().also { screen = it }.get()
    }

    private fun idleUntil(done: () -> Boolean) {
        val deadline = System.currentTimeMillis() + 10_000
        while (!done() && System.currentTimeMillis() < deadline) {
            Thread.sleep(20) // the check's own thread answers through the main looper
            shadowOf(Looper.getMainLooper()).idle()
        }
        assertTrue("timed out", done())
    }

    private fun checkIsOver() = !Updater(prefs, "0.4.2", feedUrl).isDue(System.currentTimeMillis())

    private fun shownDialogs() = ShadowDialog.getShownDialogs().filterIsInstance<AlertDialog>().filter { it.isShowing }

    private fun dialogTitled(title: String) = shownDialogs().lastOrNull { shadowOf(it).title == title }

    private fun everShown(title: String) = ShadowDialog.getShownDialogs().filterIsInstance<AlertDialog>().any { shadowOf(it).title == title }

    private fun waitForDialog(title: String): AlertDialog {
        idleUntil { dialogTitled(title) != null }
        return dialogTitled(title)!!
    }

    private fun press(dialog: AlertDialog, button: Int) {
        dialog.getButton(button).performClick()
        shadowOf(Looper.getMainLooper()).idle()
    }

    private fun views(root: View): List<View> =
        if (root is ViewGroup) listOf(root) + (0 until root.childCount).flatMap { views(root.getChildAt(it)) } else listOf(root)

    private fun tap(activity: MainActivity, text: String) {
        views(activity.window.decorView).first { it is TextView && it.text.toString() == text }.performClick()
    }

    private fun toast(): String? = ShadowToast.getTextOfLatestToast()

    @Test
    fun `a newer release is offered when the screen opens`() {
        server.answer(200, feed("v99.0.0"))
        open()
        val offer = waitForDialog("PadDisplay 99.0.0 is available")
        assertTrue(shadowOf(offer).message.toString().startsWith("Next"))
    }

    @Test
    fun `two checks at once offer the update once`() {
        server.answer(200, feed("v99.0.0"))
        val activity = open()
        tap(activity, "Check for updates now") // joins the check the screen started, before its answer is in
        waitForDialog("PadDisplay 99.0.0 is available")
        assertEquals(1, shownDialogs().size)
    }

    @Test
    fun `a skipped version is remembered`() {
        server.answer(200, feed("v99.0.0"))
        open()
        press(waitForDialog("PadDisplay 99.0.0 is available"), AlertDialog.BUTTON_NEUTRAL)
        val release = Release(Version(99, 0, 0), "v99.0.0", "", "", "", "", 0)
        assertTrue(Updater(prefs, "0.4.2", feedUrl).isSkipped(release))
    }

    @Test
    fun `a release without an APK is updated from its page`() {
        server.answer(200, feed("v99.0.0"))
        val activity = open()
        press(waitForDialog("PadDisplay 99.0.0 is available"), AlertDialog.BUTTON_POSITIVE)
        val opened = shadowOf(activity).nextStartedActivity
        assertEquals(Intent.ACTION_VIEW, opened.action)
        assertEquals("https://github.com/nezucloud/PadDisplay/releases/tag/v99.0.0", opened.dataString)
    }

    @Test
    fun `a page outside github is never opened`() {
        server.answer(200, feed("v99.0.0", pageUrl = "https://example.com/PadDisplay"))
        val activity = open()
        press(waitForDialog("PadDisplay 99.0.0 is available"), AlertDialog.BUTTON_POSITIVE)
        assertNull(shadowOf(activity).nextStartedActivity)
    }

    @Test
    fun `the automatic check says nothing when there is nothing new`() {
        server.answer(200, feed("v0.0.1"))
        open()
        idleUntil(::checkIsOver)
        assertTrue(shownDialogs().isEmpty())
        assertNull(toast())
    }

    @Test
    fun `the automatic check says nothing when it fails`() {
        server.answer(404, "not found")
        open()
        idleUntil(::checkIsOver)
        assertTrue(shownDialogs().isEmpty())
        assertNull(toast())
    }

    @Test
    fun `a check the user asked for says that PadDisplay is up to date`() {
        server.answer(200, feed("v0.0.1"))
        val activity = open()
        idleUntil(::checkIsOver)
        tap(activity, "Check for updates now")
        idleUntil { toast() != null }
        assertTrue(toast()!!.startsWith("PadDisplay is up to date"))
    }

    @Test
    fun `a check the user asked for says why it failed`() {
        server.answer(404, "not found")
        val activity = open()
        idleUntil(::checkIsOver)
        tap(activity, "Check for updates now")
        idleUntil { toast() != null }
        assertEquals("Could not check for updates: 127.0.0.1 answered 404", toast())
    }

    @Test
    fun `Update first asks to allow installs, on Android's own screen`() {
        server.answer(200, feed("v99.0.0", withApk = true))
        val activity = open()
        press(waitForDialog("PadDisplay 99.0.0 is available"), AlertDialog.BUTTON_POSITIVE)
        press(waitForDialog("Allow PadDisplay to install its updates"), AlertDialog.BUTTON_POSITIVE)
        val opened = shadowOf(activity).nextStartedActivity
        assertEquals(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, opened.action)
        assertEquals("package:${app.packageName}", opened.dataString)
    }

    @Test
    fun `coming back without the permission explains why nothing happens`() {
        server.answer(200, feed("v99.0.0", withApk = true))
        open()
        press(waitForDialog("PadDisplay 99.0.0 is available"), AlertDialog.BUTTON_POSITIVE)
        press(waitForDialog("Allow PadDisplay to install its updates"), AlertDialog.BUTTON_POSITIVE)
        screen!!.pause().resume()
        assertEquals("PadDisplay may not install apps, so Update opens the release page instead", toast())
    }

    @Test
    fun `coming back with the permission downloads the update, and a bad download is not installed`() {
        server.answer(200, feed("v99.0.0", withApk = true)) // the "APK" this server sends is the feed: the wrong size
        open()
        press(waitForDialog("PadDisplay 99.0.0 is available"), AlertDialog.BUTTON_POSITIVE)
        press(waitForDialog("Allow PadDisplay to install its updates"), AlertDialog.BUTTON_POSITIVE)
        shadowOf(app.packageManager).setCanRequestPackageInstalls(true)
        screen!!.pause().resume()
        val failure = waitForDialog("Update not installed")
        assertTrue(shadowOf(failure).message.toString().startsWith("The update was not installed: "))
        assertTrue(everShown("Updating PadDisplay"))
        assertNull(dialogTitled("Updating PadDisplay"))
    }

    @Test
    fun `Android's refusal is shown when the screen comes back, once`() {
        server.answer(200, feed("v0.0.1"))
        open()
        idleUntil(::checkIsOver)
        screen!!.pause() // Android's install screen is in front
        prefs.edit().putString(ApkInstaller.KEY_INSTALL_FAILURE, "Android did not install the update.").commit()
        screen!!.resume()
        val failure = waitForDialog("Update not installed")
        assertEquals("Android did not install the update.", shadowOf(failure).message.toString())
        press(failure, AlertDialog.BUTTON_NEGATIVE)
        screen!!.pause().resume()
        assertNull(dialogTitled("Update not installed"))
    }
}
