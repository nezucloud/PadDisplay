// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner

// Robolectric: Android's org.json is only a stub in a plain JVM test.
@RunWith(RobolectricTestRunner::class)
class ReleaseFeedTest {

    // GitHub's answer for v0.4.2 (2026-12-05), the same as host/tests/update_test.cpp, with the APK's digest in upper case.
    private val v042 = """{
      "html_url": "https://github.com/nezucloud/PadDisplay/releases/tag/v0.4.2",
      "id": 263312345,
      "tag_name": "v0.4.2",
      "target_commitish": "main",
      "name": "Automatic reconnect, upscaling on the tablet, and a stability pass",
      "draft": false,
      "prerelease": false,
      "assets": [
        {"name": "PadDisplay-0.4.2-portable.zip", "content_type": "application/x-zip-compressed", "size": 6788406,
         "digest": "sha256:c4335e7658432746e7af4f458ea0fd70f80046a4659dd2c8d29a85d291c4ecca",
         "browser_download_url": "https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay-0.4.2-portable.zip"},
        {"name": "PadDisplay-Setup-0.4.2.exe", "content_type": "application/x-msdownload", "size": 7274254,
         "digest": "sha256:b7fb908d45cca900cd19ded8e9498a2cbc2b0e00d0b54b3dbefb62e7987f4880",
         "browser_download_url": "https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay-Setup-0.4.2.exe"},
        {"name": "PadDisplay.apk", "content_type": "application/vnd.android.package-archive", "size": 2269202,
         "digest": "sha256:3CB8E64F3E0B371D0B36F61A60820B93517950C523BD5BCF3E883DD2247C44B8",
         "browser_download_url": "https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay.apk"}
      ],
      "body": "## What's new\n..."
    }"""

    private val apkDigest = "sha256:3CB8E64F3E0B371D0B36F61A60820B93517950C523BD5BCF3E883DD2247C44B8"

    private fun v042With(from: String, to: String) = ReleaseFeed.parse(v042.replace(from, to))

    @Test
    fun `the v0_4_2 release is read with its APK`() {
        val release = ReleaseFeed.parse(v042)
        assertNotNull(release)
        release!!
        assertEquals(Version(0, 4, 2), release.version)
        assertEquals("v0.4.2", release.tag)
        assertEquals("Automatic reconnect, upscaling on the tablet, and a stability pass", release.title)
        assertEquals("https://github.com/nezucloud/PadDisplay/releases/tag/v0.4.2", release.pageUrl)
        assertEquals("https://github.com/nezucloud/PadDisplay/releases/download/v0.4.2/PadDisplay.apk", release.apkUrl)
        assertEquals("3cb8e64f3e0b371d0b36f61a60820b93517950c523bd5bcf3e883dd2247c44b8", release.apkSha256)
        assertEquals(2269202L, release.apkSize)
        assertTrue(release.canInstall)
    }

    @Test
    fun `an older release's versioned APK name is found too`() {
        assertTrue(v042With("\"PadDisplay.apk\"", "\"PadDisplay-0.4.1.apk\"")!!.canInstall)
    }

    @Test
    fun `versions compare as numbers`() {
        val current = Version(0, 4, 2)
        assertTrue(Version.ofTag("v0.4.3")!! > current)
        assertTrue(Version.ofTag("v0.10.0")!! > current)
        assertTrue(Version.ofTag("1.0.0")!! > current)
        assertFalse(Version.ofTag("v0.4.2")!! > current)
        assertFalse(Version.ofTag("v0.3.9")!! > current)
    }

    @Test
    fun `tags that are no version are refused`() {
        for (tag in listOf("", "latest", "v0.4", "v0.4.3-beta", "v1.2.3.4", "+1.2.3", "v 1.2.3", "1234567.0.0", "v0.4.x"))
            assertNull(tag, Version.ofTag(tag))
    }

    @Test
    fun `a release is newer than the app only by its number`() {
        val release = ReleaseFeed.parse(v042)!!
        assertTrue(release.isNewerThan("0.4.1"))
        assertTrue("a test build's suffix", release.isNewerThan("0.4.1-test"))
        assertFalse(release.isNewerThan("0.4.2"))
        assertFalse(release.isNewerThan("0.10.0"))
        assertFalse("an unreadable own version never asks to update", release.isNewerThan("dev"))
    }

    @Test
    fun `an APK without a usable digest cannot be installed`() {
        assertFalse("no digest", v042With("\"digest\": \"$apkDigest\",", "")!!.canInstall)
        assertFalse("another algorithm", v042With(apkDigest, apkDigest.replace("sha256:", "sha512:"))!!.canInstall)
        assertFalse("too short", v042With(apkDigest, apkDigest.dropLast(1))!!.canInstall)
        assertFalse("not hex", v042With(apkDigest, apkDigest.dropLast(1) + "G")!!.canInstall)
    }

    @Test
    fun `null fields are read as missing, not as the word null`() {
        val untitled = v042With("\"Automatic reconnect, upscaling on the tablet, and a stability pass\"", "null")!!
        assertEquals("", untitled.title)
        assertTrue(untitled.canInstall)
        assertFalse("a null digest", v042With("\"$apkDigest\"", "null")!!.canInstall)
    }

    @Test
    fun `an oversized or empty APK cannot be installed`() {
        assertFalse(v042With("\"size\": 2269202", "\"size\": ${ReleaseFeed.MAX_APK_BYTES + 1}")!!.canInstall)
        assertFalse(v042With("\"size\": 2269202", "\"size\": 0")!!.canInstall)
    }

    @Test
    fun `a release without an APK cannot be installed but is still offered`() {
        val release = v042With("PadDisplay.apk\", \"content_type\"", "PadDisplay.txt\", \"content_type\"")
        assertNotNull(release)
        assertFalse(release!!.canInstall)
        assertEquals("https://github.com/nezucloud/PadDisplay/releases/tag/v0.4.2", release.pageUrl)
    }

    @Test
    fun `drafts, pre-releases and junk are no release`() {
        assertNull(v042With("\"draft\": false", "\"draft\": true"))
        assertNull(v042With("\"prerelease\": false", "\"prerelease\": true"))
        assertNull(v042With("\"tag_name\": \"v0.4.2\"", "\"tag_name\": \"v0.4.3-rc1\""))
        assertNull(ReleaseFeed.parse(""))
        assertNull(ReleaseFeed.parse("not json"))
        assertNull(ReleaseFeed.parse("[]"))
        assertNull(ReleaseFeed.parse("""{"tag_name": 5}"""))
    }
}
