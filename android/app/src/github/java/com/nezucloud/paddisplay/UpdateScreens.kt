// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.app.Activity
import android.app.AlertDialog
import android.content.ActivityNotFoundException
import android.content.Intent
import android.content.SharedPreferences
import android.content.pm.ApplicationInfo
import android.net.Uri
import android.provider.Settings
import android.widget.Toast

fun appUpdates(activity: Activity, prefs: SharedPreferences, appVersion: String): AppUpdates? = UpdateScreens(activity, prefs, appVersion)

/**
 * The connect screen's update alerts: a newer release is offered, Android's permission to install is asked for, the download
 * is shown, and so is any failure. UI thread only: the network waits in [Updater] and [ApkInstaller]. The connect screen
 * passes on its lifecycle; a session never runs any of it.
 */
class UpdateScreens(private val activity: Activity, private val prefs: SharedPreferences, private val appVersion: String) : AppUpdates {

    override val enabledKey get() = Updater.KEY_ENABLED

    private val debuggable get() = (activity.applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE) != 0
    private val updater by lazy { Updater(prefs, appVersion, updateFeed()) }
    private var apkInstaller: ApkInstaller? = null
    private var offer: AlertDialog? = null // checks that overlap all answer with the same release: it is offered once

    private val installFailureListener = SharedPreferences.OnSharedPreferenceChangeListener { _, key ->
        if (key == ApkInstaller.KEY_INSTALL_FAILURE) showInstallFailure()
    }

    override fun onCreate(intent: Intent) {
        if (rememberDebugUpdateFeed(intent)) checkForUpdate(userAsked = false)
    }

    override fun onResume() {
        prefs.registerOnSharedPreferenceChangeListener(installFailureListener)
        showInstallFailure()
        if (prefs.getBoolean(KEY_UPDATE_AFTER_PERMISSION, false)) resumeUpdateAfterPermission()
        else if (updater.isDue(System.currentTimeMillis())) checkForUpdate(userAsked = false)
    }

    override fun onPause() {
        prefs.unregisterOnSharedPreferenceChangeListener(installFailureListener)
    }

    override fun onDestroy() {
        apkInstaller?.cancel() // a download left behind is not installed later over another app
    }

    /** It always answers, and offers even a skipped version. */
    override fun checkNow() = checkForUpdate(userAsked = true)

    // The automatic check speaks only when there is something new.
    private fun checkForUpdate(userAsked: Boolean, onNewer: (Release) -> Unit = ::offerUpdate) {
        updater.check { result ->
            if (activity.isFinishing || activity.isDestroyed) return@check
            when (result) {
                is Updater.Result.Newer -> if (userAsked || !updater.isSkipped(result.release)) onNewer(result.release)
                is Updater.Result.Current -> if (userAsked) toast("PadDisplay is up to date (v$appVersion)")
                is Updater.Result.Failed -> if (userAsked) toast("Could not check for updates: ${result.reason}")
            }
        }
    }

    // A release without a checkable APK (no digest from GitHub) is only offered as its page.
    private fun offerUpdate(release: Release) {
        if (offer?.isShowing == true) return
        val action = if (release.canInstall) "Update downloads it (${megabytes(release.apkSize)}) and Android asks you to install it."
            else "Update opens the release page, where you can download the new version."
        val message = listOf(release.title, "This tablet has PadDisplay $appVersion. $action").filter { it.isNotEmpty() }.joinToString("\n\n")
        offer = AlertDialog.Builder(activity)
            .setTitle("PadDisplay ${release.version} is available")
            .setMessage(message)
            .setPositiveButton("Update") { _, _ -> if (release.canInstall) installUpdate(release) else openReleasePage(release.pageUrl) }
            .setNeutralButton("Skip this version") { _, _ -> updater.skip(release) }
            .setNegativeButton("Later", null)
            .show()
    }

    private fun installUpdate(release: Release) {
        if (activity.packageManager.canRequestPackageInstalls()) downloadUpdate(release) else askToAllowInstalls(release)
    }

    // Android lets an app install APKs only after the user allows it on a settings screen of its own. Coming back from there, the
    // release is fetched again (resumeUpdateAfterPermission), since Android may have restarted this app meanwhile.
    private fun askToAllowInstalls(release: Release) {
        AlertDialog.Builder(activity)
            .setTitle("Allow PadDisplay to install its updates")
            .setMessage("Android asks once. On the next screen switch on \"Allow from this source\", then come back to PadDisplay.")
            .setPositiveButton("Continue") { _, _ ->
                prefs.edit().putBoolean(KEY_UPDATE_AFTER_PERMISSION, true).apply()
                try {
                    activity.startActivity(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${activity.packageName}")))
                } catch (e: ActivityNotFoundException) {
                    prefs.edit().remove(KEY_UPDATE_AFTER_PERMISSION).apply()
                    openReleasePage(release.pageUrl)
                }
            }
            .setNegativeButton("Open the release page") { _, _ -> openReleasePage(release.pageUrl) }
            .show()
    }

    private fun resumeUpdateAfterPermission() {
        prefs.edit().remove(KEY_UPDATE_AFTER_PERMISSION).apply()
        if (!activity.packageManager.canRequestPackageInstalls()) {
            toast("PadDisplay may not install apps, so Update opens the release page instead")
            return
        }
        checkForUpdate(userAsked = true) { release -> if (release.canInstall) downloadUpdate(release) else offerUpdate(release) }
    }

    private fun downloadUpdate(release: Release) {
        val installer = ApkInstaller(activity, appVersion, debuggable).also { apkInstaller = it }
        val progress = AlertDialog.Builder(activity)
            .setTitle("Updating PadDisplay")
            .setMessage("Downloading PadDisplay ${release.version} (${megabytes(release.apkSize)})…")
            .setNegativeButton("Cancel") { _, _ -> installer.cancel() }
            .setCancelable(false)
            .show()
        installer.install(release) { result ->
            if (activity.isFinishing || activity.isDestroyed) return@install
            progress.dismiss()
            if (result is ApkInstaller.Result.Failed) showUpdateFailure("The update was not installed: ${result.reason}.", release.pageUrl)
        }
    }

    // Android's refusal arrives through InstallResultReceiver, often while its own install screen is in front: shown on return.
    private fun showInstallFailure() {
        ApkInstaller.takeFailure(prefs)?.let { showUpdateFailure(it, ReleaseFeed.LATEST_PAGE_URL) }
    }

    private fun showUpdateFailure(text: String, pageUrl: String) {
        AlertDialog.Builder(activity)
            .setTitle("Update not installed")
            .setMessage(text)
            .setPositiveButton("Open the release page") { _, _ -> openReleasePage(pageUrl) }
            .setNegativeButton("Close", null)
            .show()
    }

    private fun megabytes(bytes: Long) = "%.1f MB".format(bytes / 1_048_576.0)

    private fun openReleasePage(pageUrl: String) {
        if (!UpdateUrls.isOnGitHub(pageUrl)) return
        try {
            activity.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(pageUrl)))
        } catch (e: ActivityNotFoundException) {
            toast("No browser on this tablet: $pageUrl")
        }
    }

    /**
     * Debug builds only, for testing the update check against a feed of one's own:
     * `adb shell am start -n com.nezucloud.paddisplay/.MainActivity --es updateFeed http://127.0.0.1:8000/latest.json`
     * (with `adb reverse tcp:8000 tcp:8000`) checks it now and from then on; an empty value goes back to GitHub. true = one was given.
     */
    private fun rememberDebugUpdateFeed(intent: Intent): Boolean {
        val feed = intent.getStringExtra(EXTRA_UPDATE_FEED) ?: return false
        if (!debuggable) return false
        prefs.edit().putString(KEY_DEBUG_UPDATE_FEED, feed).apply()
        return true
    }

    private fun updateFeed(): String {
        val testFeed = prefs.getString(KEY_DEBUG_UPDATE_FEED, "").orEmpty()
        return if (testFeed.isNotEmpty() && Updater.isAllowedFeed(testFeed, debuggable)) testFeed else ReleaseFeed.LATEST_URL
    }

    private fun toast(text: String) = Toast.makeText(activity, text, Toast.LENGTH_LONG).show()

    private companion object {
        const val EXTRA_UPDATE_FEED = "updateFeed"
        const val KEY_DEBUG_UPDATE_FEED = "debugUpdateFeed"
        const val KEY_UPDATE_AFTER_PERMISSION = "updateAfterPermission"
    }
}
