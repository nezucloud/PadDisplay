// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.content.Intent

/**
 * How the connect screen drives the app's own updates. Each version of the app has its own appUpdates(): the one from GitHub
 * updates itself (UpdateScreens), the one from Google Play has none, since Play updates it and forbids anything else.
 */
interface AppUpdates {
    /** The setting that turns the automatic check on and off. */
    val enabledKey: String

    fun onCreate(intent: Intent)
    fun onResume()
    fun onPause()
    fun onDestroy()

    /** The "Check for updates now" button. */
    fun checkNow()
}
