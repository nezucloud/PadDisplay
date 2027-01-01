// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.app.Activity
import android.content.SharedPreferences

/** Google Play updates this version, so the connect screen has nothing to check or to offer. */
@Suppress("UNUSED_PARAMETER") // the same call as in the GitHub version
fun appUpdates(activity: Activity, prefs: SharedPreferences, appVersion: String): AppUpdates? = null
