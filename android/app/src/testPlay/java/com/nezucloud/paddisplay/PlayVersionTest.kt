// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.Manifest
import android.content.pm.PackageManager
import android.view.View
import android.view.ViewGroup
import android.widget.TextView
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment

/** Google Play refuses an app that updates itself: nothing of the GitHub version's updater may get into this one. */
@RunWith(RobolectricTestRunner::class)
class PlayVersionTest {

    private fun texts(view: View): List<String> = when (view) {
        is ViewGroup -> (0 until view.childCount).flatMap { texts(view.getChildAt(it)) }
        is TextView -> listOf(view.text.toString())
        else -> emptyList()
    }

    @Test
    fun `the app does not ask to install packages`() {
        val app = RuntimeEnvironment.getApplication()
        val permissions = app.packageManager.getPackageInfo(app.packageName, PackageManager.GET_PERMISSIONS).requestedPermissions!!
        assertTrue(Manifest.permission.INTERNET in permissions) // the list is the app's own
        assertFalse(Manifest.permission.REQUEST_INSTALL_PACKAGES in permissions)
    }

    @Test
    fun `the connect screen says nothing about updates`() {
        val activity = Robolectric.buildActivity(MainActivity::class.java).setup().get()
        val shown = texts(activity.window.decorView)
        assertTrue("Connect over USB" in shown)
        assertTrue(shown.none { it.contains("update", ignoreCase = true) })
    }
}
