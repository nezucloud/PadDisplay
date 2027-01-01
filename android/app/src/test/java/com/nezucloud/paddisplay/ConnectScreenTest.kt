// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.graphics.Insets
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import java.io.File

@RunWith(RobolectricTestRunner::class)
class ConnectScreenTest {

    // Since Android 15 it is drawn behind the clock and the gesture bar, and has to keep clear of them itself.
    @Test
    fun `the page keeps clear of the system bars`() {
        val activity = Robolectric.buildActivity(MainActivity::class.java).setup().get()
        val page = activity.findViewById<ViewGroup>(android.R.id.content).getChildAt(0)
        val bars = Insets.of(30, 120, 10, 50)

        page.dispatchApplyWindowInsets(WindowInsets.Builder().setInsets(WindowInsets.Type.systemBars(), bars).build())

        assertEquals(bars, Insets.of(page.paddingLeft, page.paddingTop, page.paddingRight, page.paddingBottom))
    }

    @Test
    fun `the privacy policy opens, and its page is in this repository`() {
        val activity = Robolectric.buildActivity(MainActivity::class.java).setup().get()
        val found = ArrayList<View>()
        activity.window.decorView.findViewsWithText(found, "Privacy policy", View.FIND_VIEWS_WITH_TEXT)

        found.single().performClick()

        val page = shadowOf(activity).nextStartedActivity.data.toString().removePrefix("https://github.com/nezucloud/PadDisplay/blob/main/")
        assertTrue(page, File("../../$page").isFile) // tests run in android/app
    }
}
