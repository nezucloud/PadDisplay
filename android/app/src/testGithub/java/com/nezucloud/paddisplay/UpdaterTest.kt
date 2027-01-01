// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.content.Context
import android.content.SharedPreferences
import android.os.Looper
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.Shadows.shadowOf

@RunWith(RobolectricTestRunner::class)
class UpdaterTest {

    private lateinit var prefs: SharedPreferences
    private var server: TestHttpServer? = null
    private val t0 = 1_800_000_000_000L
    private val hour = 60L * 60 * 1000

    @Before
    fun openPrefs() {
        prefs = RuntimeEnvironment.getApplication().getSharedPreferences("test", Context.MODE_PRIVATE)
        prefs.edit().clear().commit()
    }

    @After
    fun stopServer() {
        server?.close()
    }

    private fun updater(feed: String = ReleaseFeed.LATEST_URL, appVersion: String = "0.4.2") = Updater(prefs, appVersion, feed)

    private fun release(tag: String) = Release(Version.ofTag(tag)!!, tag, "", "", "", "", 0)

    @Test
    fun `the first check is due at once`() {
        assertTrue(updater().isDue(t0))
    }

    @Test
    fun `after an answer the next check is a day later`() {
        val updater = updater()
        updater.record(Updater.Result.Current, t0)
        assertFalse(updater.isDue(t0 + 23 * hour))
        assertTrue(updater.isDue(t0 + 24 * hour))
    }

    @Test
    fun `a check without an answer is tried again an hour later, not at every return`() {
        val updater = updater()
        updater.record(Updater.Result.Failed("offline"), t0)
        assertFalse(updater.isDue(t0 + 59 * 60 * 1000))
        assertTrue(updater.isDue(t0 + hour))
    }

    @Test
    fun `a failure does not move the day of the last answer`() {
        val updater = updater()
        updater.record(Updater.Result.Current, t0)
        updater.record(Updater.Result.Failed("offline"), t0 + 2 * hour)
        assertTrue(updater.isDue(t0 + 24 * hour))
    }

    @Test
    fun `a clock set back makes the check due`() {
        val updater = updater()
        updater.record(Updater.Result.Current, t0)
        assertTrue(updater.isDue(t0 - hour))
    }

    @Test
    fun `switched off, a check is never due`() {
        prefs.edit().putBoolean(Updater.KEY_ENABLED, false).commit()
        assertFalse(updater().isDue(t0))
    }

    @Test
    fun `a skipped version stays skipped, a newer one does not`() {
        val updater = updater()
        updater.skip(release("v0.4.3"))
        assertTrue(updater.isSkipped(release("v0.4.3")))
        assertFalse(updater.isSkipped(release("v0.4.4")))
    }

    @Test
    fun `only GitHub's feed is read, except a debug build's feed on this tablet`() {
        assertTrue(Updater.isAllowedFeed(ReleaseFeed.LATEST_URL, debuggable = false))
        assertFalse(Updater.isAllowedFeed("http://127.0.0.1:8000/latest.json", debuggable = false))
        assertTrue(Updater.isAllowedFeed("http://127.0.0.1:8000/latest.json", debuggable = true))
        assertFalse(Updater.isAllowedFeed("http://192.168.1.9:8000/latest.json", debuggable = true))
        assertFalse(Updater.isAllowedFeed("https://example.com/latest.json", debuggable = true))
    }

    // The real fetch, against a feed served on this machine.
    private fun serve(status: Int, body: String): String {
        val server = TestHttpServer().also { this.server = it }
        server.answer(status, body)
        return "${server.url}/latest.json"
    }

    private fun checkAgainst(feed: String, appVersion: String = "0.4.2"): Updater.Result {
        var result: Updater.Result? = null
        updater(feed, appVersion).check { result = it }
        idleUntil { result != null }
        return result ?: throw AssertionError("no answer")
    }

    private fun idleUntil(done: () -> Boolean) {
        val deadline = System.currentTimeMillis() + 10_000
        while (!done() && System.currentTimeMillis() < deadline) {
            Thread.sleep(20) // the check's own thread answers through the main looper
            shadowOf(Looper.getMainLooper()).idle()
        }
    }

    private val feedV043 = """{"tag_name": "v0.4.3", "name": "Next", "html_url": "https://github.com/nezucloud/PadDisplay/releases/tag/v0.4.3",
        "draft": false, "prerelease": false, "assets": []}"""

    @Test
    fun `a newer release in the feed is reported as newer`() {
        val result = checkAgainst(serve(200, feedV043))
        assertTrue(result is Updater.Result.Newer)
        assertEquals("v0.4.3", (result as Updater.Result.Newer).release.tag)
    }

    @Test
    fun `the same version is current`() {
        assertTrue(checkAgainst(serve(200, feedV043), appVersion = "0.4.3") is Updater.Result.Current)
    }

    @Test
    fun `an error answer is a failed check that says why`() {
        val result = checkAgainst(serve(404, "not found"))
        assertEquals("127.0.0.1 answered 404", (result as Updater.Result.Failed).reason)
    }

    @Test
    fun `an oversized answer is refused`() {
        val result = checkAgainst(serve(200, " ".repeat((1 shl 20) + 1)))
        assertTrue((result as Updater.Result.Failed).reason.contains("larger than"))
    }

    @Test
    fun `an answer that is no release is a failed check`() {
        assertTrue(checkAgainst(serve(200, "{}")) is Updater.Result.Failed)
    }

    @Test
    fun `a check asked for while one is under way gets that answer too`() {
        val updater = updater(serve(200, feedV043), "0.4.2")
        val results = mutableListOf<Updater.Result>()
        updater.check { results += it }
        updater.check { results += it }
        idleUntil { results.size == 2 }
        assertEquals(2, results.size)
        assertTrue(results.all { it is Updater.Result.Newer })
    }

    @Test
    fun `a check records its time, so the next is not due at once`() {
        checkAgainst(serve(200, feedV043))
        assertFalse(updater().isDue(System.currentTimeMillis()))
    }
}
