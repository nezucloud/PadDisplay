// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.app.Activity
import android.app.AlertDialog
import android.content.SharedPreferences

/**
 * The user's agreement to ShortcutService, which sees every key of a connected keyboard. Google Play wants it explained in the
 * app, not only in Android's settings, and agreed to before it is used. UI thread.
 */
class ShortcutConsent(private val activity: Activity, private val prefs: SharedPreferences) {

    companion object {
        private const val KEY_AGREED = "shortcutsAgreed"

        fun isGiven(prefs: SharedPreferences) = prefs.getBoolean(KEY_AGREED, false)
    }

    private var question: AlertDialog? = null

    /** Agreed or declined. Who declined is only asked again on request. */
    val isAnswered get() = prefs.contains(KEY_AGREED)

    fun ask(onAnswer: (agreed: Boolean) -> Unit) {
        if (question?.isShowing == true) return // the user left the app and came back to it
        fun answer(agreed: Boolean) {
            prefs.edit().putBoolean(KEY_AGREED, agreed).apply()
            onAnswer(agreed)
        }
        question = AlertDialog.Builder(activity)
            .setTitle("Send keyboard shortcuts to your PC?")
            .setMessage(
                "Android keeps shortcuts like Alt+Tab and the Windows key for itself. To send them to your PC instead, PadDisplay " +
                    "needs an accessibility service called \"PadDisplay keyboard shortcuts\".\n\n" +
                    "What it sees: every key you press on a keyboard connected to this device, also when you type a password. " +
                    "It sees them only while the PC's picture is open and connected.\n\n" +
                    "What happens with them: PadDisplay sends them to your PC, as if you typed there. It does not save them or " +
                    "send them to anyone else.\n\n" +
                    "The service never reads your screen. You can switch it off at any time in Android's accessibility settings."
            )
            .setPositiveButton("Agree") { _, _ -> answer(true) }
            .setNegativeButton("Not now") { _, _ -> answer(false) }
            .setOnCancelListener { answer(false) } // Back or a tap outside is not a yes
            .show()
    }
}
