// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.content.pm.PackageInstaller
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.security.MessageDigest

class ApkInstallerTest {

    private val apk = ByteArray(200_000) { (it * 31).toByte() } // over three of the copy's buffers
    private val apkSha256 = MessageDigest.getInstance("SHA-256").digest(apk).joinToString("") { "%02x".format(it) }

    /** What reached the install session, or the reason the copy refused. */
    private fun copy(bytes: ByteArray, size: Long = apk.size.toLong(), sha256: String = apkSha256, cancelled: Boolean = false): Pair<ByteArray, String?> {
        val out = ByteArrayOutputStream()
        val error = try {
            ApkInstaller.copyVerified(ByteArrayInputStream(bytes), out, size, sha256) { cancelled }
            null
        } catch (e: IOException) {
            e.message
        }
        return out.toByteArray() to error
    }

    @Test
    fun `the listed bytes are copied whole`() {
        val (written, error) = copy(apk)
        assertEquals(null, error)
        assertArrayEquals(apk, written)
    }

    @Test
    fun `other bytes of the same size are refused`() {
        val tampered = apk.copyOf().also { it[123_456] = (it[123_456] + 1).toByte() }
        assertTrue(copy(tampered).second!!.contains("SHA-256"))
    }

    @Test
    fun `a download longer than listed is refused before the extra bytes are written`() {
        val (written, error) = copy(apk + ByteArray(10))
        assertTrue(error!!.contains("larger than"))
        assertTrue(written.size <= apk.size)
    }

    @Test
    fun `a download cut short is refused`() {
        assertTrue(copy(apk.copyOf(150_000)).second!!.contains("ended after 150000"))
    }

    @Test
    fun `a cancelled download stops`() {
        val (written, error) = copy(apk, cancelled = true)
        assertEquals("cancelled", error)
        assertEquals(0, written.size)
    }

    @Test
    fun `only github's download links are fetched, except a debug build's test server`() {
        val asset = "https://github.com/nezucloud/PadDisplay/releases/download/v0.4.3/PadDisplay.apk"
        assertTrue(ApkInstaller.isAllowedApk(asset, debuggable = false))
        assertFalse(ApkInstaller.isAllowedApk("http://github.com/nezucloud/PadDisplay/releases/download/v0.4.3/PadDisplay.apk", debuggable = false))
        assertFalse(ApkInstaller.isAllowedApk("https://github.com.evil.example/PadDisplay.apk", debuggable = false))
        assertFalse(ApkInstaller.isAllowedApk("http://127.0.0.1:8000/PadDisplay.apk", debuggable = false))
        assertTrue(ApkInstaller.isAllowedApk("http://127.0.0.1:8000/PadDisplay.apk", debuggable = true))
    }

    @Test
    fun `a refusal over the signing key says how to get the update anyway`() {
        val text = InstallResultReceiver.failureText(PackageInstaller.STATUS_FAILURE_CONFLICT, "INSTALL_FAILED_UPDATE_INCOMPATIBLE")
        assertTrue(text.contains("different key"))
        assertTrue(text.contains("Uninstall PadDisplay"))
        assertTrue(text.endsWith("(INSTALL_FAILED_UPDATE_INCOMPATIBLE)"))
    }
}
