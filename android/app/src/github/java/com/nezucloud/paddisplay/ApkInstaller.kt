// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.SharedPreferences
import android.content.pm.PackageInstaller
import android.os.Build
import android.os.Handler
import android.os.Looper
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.security.MessageDigest

/**
 * Installs a release's APK. The download goes straight into an Android install session (no copy in this app's storage), is
 * checked against the size and SHA-256 GitHub lists for it, and only then goes to Android, which asks the user and refuses an
 * APK signed with another key. The connect screen starts it, never a session; the download waits on its own thread.
 */
class ApkInstaller(private val context: Context, private val appVersion: String, private val debuggable: Boolean) {

    sealed interface Result {
        object Handed : Result // Android has it: its own screen asks the user, InstallResultReceiver hears the outcome
        object Cancelled : Result
        class Failed(val reason: String) : Result
    }

    private val main = Handler(Looper.getMainLooper())
    @Volatile private var cancelled = false

    /** UI thread. [onDone] runs on the UI thread. */
    fun install(release: Release, onDone: (Result) -> Unit) {
        cancelled = false
        Thread({
            val result = try {
                downloadAndCommit(release)
                Result.Handed
            } catch (e: Exception) { // IOException, and PackageInstaller's SecurityException or IllegalStateException
                if (cancelled) Result.Cancelled else Result.Failed(e.message ?: e.javaClass.simpleName)
            }
            main.post { onDone(result) }
        }, "PadUpdateDownload").start()
    }

    /** Stops a download before it reaches Android. */
    fun cancel() {
        cancelled = true
    }

    private fun downloadAndCommit(release: Release) {
        if (!release.canInstall || !isAllowedApk(release.apkUrl, debuggable)) throw IOException("this release has no APK PadDisplay can check")
        val installer = context.packageManager.packageInstaller
        val params = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL).apply {
            setAppPackageName(context.packageName)
            setSize(release.apkSize)
        }
        val sessionId = installer.createSession(params)
        val session = installer.openSession(sessionId)
        var committed = false
        try {
            val connection = UpdateHttp.get(release.apkUrl, appVersion)
            try {
                connection.inputStream.use { input ->
                    session.openWrite(APK_NAME, 0, release.apkSize).use { output ->
                        copyVerified(input, output, release.apkSize, release.apkSha256) { cancelled }
                        session.fsync(output)
                    }
                }
            } finally {
                connection.disconnect()
            }
            if (cancelled) throw IOException("cancelled")
            session.commit(InstallResultReceiver.statusSender(context, sessionId))
            committed = true
        } finally {
            if (!committed) session.abandon() // nothing unchecked is ever left with Android
            session.close()
        }
    }

    companion object {
        private const val APK_NAME = "PadDisplay.apk"
        const val KEY_INSTALL_FAILURE = "updateInstallFailure"

        /** A release's APK link is on github.com (which sends the download on to GitHub's file host), or a debug build's test server. */
        fun isAllowedApk(url: String, debuggable: Boolean) = UpdateUrls.isOnGitHub(url) || UpdateUrls.isDebugServer(url, debuggable)

        /**
         * Copies exactly [size] bytes whose SHA-256 is [sha256]. Anything else (more, fewer or other bytes, or [cancelled]) is an
         * [IOException], and the caller drops what was written.
         */
        internal fun copyVerified(input: InputStream, output: OutputStream, size: Long, sha256: String, cancelled: () -> Boolean) {
            val digest = MessageDigest.getInstance("SHA-256")
            val buffer = ByteArray(64 * 1024)
            var total = 0L
            while (true) {
                if (cancelled()) throw IOException("cancelled")
                val n = input.read(buffer)
                if (n < 0) break
                total += n
                if (total > size) throw IOException("the download is larger than the $size bytes GitHub lists")
                digest.update(buffer, 0, n)
                output.write(buffer, 0, n)
            }
            if (total != size) throw IOException("the download ended after $total of $size bytes")
            val hex = digest.digest().joinToString("") { "%02x".format(it) }
            if (hex != sha256) throw IOException("the download's SHA-256 is not the one GitHub lists")
        }

        /** The failure InstallResultReceiver left for the connect screen, once. */
        fun takeFailure(prefs: SharedPreferences): String? {
            val text = prefs.getString(KEY_INSTALL_FAILURE, null) ?: return null
            prefs.edit().remove(KEY_INSTALL_FAILURE).apply()
            return text
        }
    }
}

/** Android's answers about a committed update: first "ask the user", then the outcome. */
class InstallResultReceiver : BroadcastReceiver() {

    override fun onReceive(context: Context, intent: Intent) {
        when (val status = intent.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)) {
            // Starting it is allowed: the connect screen is in front, showing the download.
            PackageInstaller.STATUS_PENDING_USER_ACTION -> confirmation(intent)?.let { context.startActivity(it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
            PackageInstaller.STATUS_SUCCESS, PackageInstaller.STATUS_FAILURE_ABORTED -> Unit // updated (this process is replaced), or the user said no
            else -> context.getSharedPreferences("settings", Context.MODE_PRIVATE).edit()
                .putString(ApkInstaller.KEY_INSTALL_FAILURE, failureText(status, intent.getStringExtra(PackageInstaller.EXTRA_STATUS_MESSAGE)))
                .apply()
        }
    }

    private fun confirmation(intent: Intent): Intent? =
        if (Build.VERSION.SDK_INT >= 33) intent.getParcelableExtra(Intent.EXTRA_INTENT, Intent::class.java)
        else @Suppress("DEPRECATION") intent.getParcelableExtra(Intent.EXTRA_INTENT)

    companion object {
        fun statusSender(context: Context, sessionId: Int) = PendingIntent.getBroadcast(
            context, sessionId, Intent(context, InstallResultReceiver::class.java),
            // Mutable: Android adds the status to it. Safe, as the intent names this receiver.
            PendingIntent.FLAG_UPDATE_CURRENT or (if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0),
        ).intentSender

        internal fun failureText(status: Int, detail: String?): String {
            val text = when (status) {
                PackageInstaller.STATUS_FAILURE_CONFLICT -> "Android refused the update, most likely because this tablet's PadDisplay is " +
                    "signed with a different key (v0.4.1 was). Uninstall PadDisplay, then install the new APK from the release page."
                PackageInstaller.STATUS_FAILURE_STORAGE -> "There is not enough free storage on this tablet for the update."
                PackageInstaller.STATUS_FAILURE_INCOMPATIBLE -> "The new version does not run on this tablet."
                else -> "Android did not install the update."
            }
            return if (detail.isNullOrEmpty()) text else "$text\n\n($detail)"
        }
    }
}
