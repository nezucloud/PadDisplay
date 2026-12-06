// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.content.SharedPreferences
import android.os.Handler
import android.os.Looper
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.io.InputStream

/**
 * The tablet's update check: is a newer PadDisplay out on GitHub? The connect screen runs it, never a session (whose reader,
 * decoder and UI threads are the hot ones). The network waits on its own short-lived thread; the answer comes back on the
 * UI thread.
 */
class Updater(private val prefs: SharedPreferences, private val appVersion: String, private val feedUrl: String) {

    sealed interface Result {
        class Newer(val release: Release) : Result
        object Current : Result
        class Failed(val reason: String) : Result
    }

    private val main = Handler(Looper.getMainLooper())
    private val waiting = mutableListOf<(Result) -> Unit>() // UI thread only: who gets the answer of the check under way

    val enabled get() = prefs.getBoolean(KEY_ENABLED, true)

    /** Once a day after a check that got an answer; an hour after one that did not (offline), so it is not retried at every return to this screen. */
    fun isDue(nowMs: Long): Boolean {
        val sinceAnswer = nowMs - prefs.getLong(KEY_ANSWERED_AT, 0)
        val sinceTry = nowMs - prefs.getLong(KEY_TRIED_AT, 0)
        // Negative when the clock was set back: then the stored time is no guide, so check.
        fun passed(since: Long, interval: Long) = since < 0 || since >= interval
        return enabled && passed(sinceAnswer, DAY_MS) && passed(sinceTry, RETRY_MS)
    }

    fun isSkipped(release: Release) = prefs.getString(KEY_SKIPPED, null) == release.tag

    fun skip(release: Release) = prefs.edit().putString(KEY_SKIPPED, release.tag).apply()

    /** UI thread. [onDone] runs on the UI thread; a call while a check is under way gets that check's answer too. */
    fun check(onDone: (Result) -> Unit) {
        waiting += onDone
        if (waiting.size > 1) return
        Thread({
            val result = fetch()
            main.post {
                record(result, System.currentTimeMillis())
                val callers = waiting.toList()
                waiting.clear()
                callers.forEach { it(result) }
            }
        }, "PadUpdateCheck").start()
    }

    internal fun record(result: Result, nowMs: Long) {
        val edit = prefs.edit().putLong(KEY_TRIED_AT, nowMs)
        if (result !is Result.Failed) edit.putLong(KEY_ANSWERED_AT, nowMs)
        edit.apply()
    }

    private fun fetch(): Result = try {
        val release = ReleaseFeed.parse(download(feedUrl))
        when {
            release == null -> Result.Failed("the answer is no release PadDisplay understands")
            release.isNewerThan(appVersion) -> Result.Newer(release)
            else -> Result.Current
        }
    } catch (e: IOException) {
        Result.Failed(e.message ?: e.javaClass.simpleName)
    }

    private fun download(url: String): String {
        val connection = UpdateHttp.get(url, appVersion, GITHUB_API_HEADERS)
        try {
            return connection.inputStream.use { readAtMost(it, MAX_FEED_BYTES) }
        } finally {
            connection.disconnect()
        }
    }

    private fun readAtMost(input: InputStream, maxBytes: Int): String {
        val out = ByteArrayOutputStream()
        val buffer = ByteArray(16 * 1024)
        while (true) {
            val n = input.read(buffer)
            if (n < 0) return out.toString(Charsets.UTF_8.name())
            if (out.size() + n > maxBytes) throw IOException("the answer is larger than $maxBytes bytes")
            out.write(buffer, 0, n)
        }
    }

    companion object {
        const val KEY_ENABLED = "checkUpdates"
        private const val KEY_ANSWERED_AT = "updateAnsweredAt"
        private const val KEY_TRIED_AT = "updateTriedAt"
        private const val KEY_SKIPPED = "updateSkipped"
        private const val DAY_MS = 24L * 60 * 60 * 1000
        private const val RETRY_MS = 60L * 60 * 1000
        private const val MAX_FEED_BYTES = 1 shl 20 // GitHub's answer for a release is a few kB; its notes make up most of it
        private val GITHUB_API_HEADERS = mapOf("Accept" to "application/vnd.github+json", "X-GitHub-Api-Version" to "2022-11-28")

        /** Only https from GitHub's API is read, except a debug build's test feed on this tablet (adb reverse). */
        fun isAllowedFeed(url: String, debuggable: Boolean) =
            url == ReleaseFeed.LATEST_URL || UpdateUrls.isDebugServer(url, debuggable)
    }
}
