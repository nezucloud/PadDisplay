// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.json.JSONException
import org.json.JSONObject

/** major.minor.patch, compared as numbers: 0.10.0 is newer than 0.4.2. */
data class Version(val major: Int, val minor: Int, val patch: Int) : Comparable<Version> {

    override fun compareTo(other: Version) = compareValuesBy(this, other, Version::major, Version::minor, Version::patch)

    override fun toString() = "$major.$minor.$patch"

    companion object {
        private val TAG = Regex("""[vV]?(\d{1,6})\.(\d{1,6})\.(\d{1,6})""")
        private val LEADING = Regex("""^(\d{1,6})\.(\d{1,6})\.(\d{1,6})""")

        /** A release tag, "v0.4.3" or "0.4.3". Anything else (a pre-release suffix, missing parts) is no version: never newer. */
        fun ofTag(tag: String): Version? = TAG.matchEntire(tag)?.let(::fromMatch)

        /** This app's own versionName. A test build may carry a suffix ("0.4.1-test"): its number still counts. */
        fun ofApp(versionName: String): Version? = LEADING.find(versionName)?.let(::fromMatch)

        private fun fromMatch(match: MatchResult) =
            match.groupValues.let { Version(it[1].toInt(), it[2].toInt(), it[3].toInt()) }
    }
}

/** The newest published PadDisplay release, as the tablet's update check sees it. */
class Release(
    val version: Version,
    val tag: String,     // as published, e.g. v0.4.3
    val title: String,   // the release's name, shown in the alert
    val pageUrl: String, // the release page on github.com
    val apkUrl: String,
    val apkSha256: String, // lower-case hex, from GitHub's own digest of the uploaded file
    val apkSize: Long,
) {
    /** Only an APK whose digest GitHub reported is installed: the download is checked against it. */
    val canInstall get() = apkUrl.isNotEmpty() && apkSha256.length == 64 && apkSize in 1..ReleaseFeed.MAX_APK_BYTES

    fun isNewerThan(versionName: String) = Version.ofApp(versionName)?.let { version > it } ?: false
}

/** GitHub's "latest release" answer read into a [Release]. Parsing only: no network here. */
object ReleaseFeed {
    /** Drafts and pre-releases never show up here: publishing a release is what makes tablets see it. */
    const val LATEST_URL = "https://api.github.com/repos/nezucloud/PadDisplay/releases/latest"
    const val LATEST_PAGE_URL = "https://github.com/nezucloud/PadDisplay/releases/latest"

    /** An APK larger than this is refused: the real one is about 2 MB, and the download goes to the tablet's storage. */
    const val MAX_APK_BYTES = 64L shl 20

    private const val DIGEST_PREFIX = "sha256:"

    /** null: not JSON, a draft or pre-release, or a tag that is no version. */
    fun parse(json: String): Release? {
        val root = try {
            JSONObject(json)
        } catch (e: JSONException) {
            return null
        }
        if (root.optBoolean("draft") || root.optBoolean("prerelease")) return null
        val tag = root.stringOrEmpty("tag_name")
        val version = Version.ofTag(tag) ?: return null
        val apk = findApk(root)
        return Release(
            version, tag, root.stringOrEmpty("name"), root.stringOrEmpty("html_url"),
            apk?.stringOrEmpty("browser_download_url").orEmpty(),
            sha256FromDigest(apk?.stringOrEmpty("digest").orEmpty()),
            apk?.optLong("size") ?: 0,
        )
    }

    /** v0.4.2 names it PadDisplay.apk, older releases PadDisplay-<version>.apk: the one asset that is an APK. */
    private fun findApk(root: JSONObject): JSONObject? {
        val assets = root.optJSONArray("assets") ?: return null
        return (0 until assets.length()).asSequence()
            .mapNotNull { assets.optJSONObject(it) }
            .firstOrNull { it.stringOrEmpty("name").endsWith(".apk", ignoreCase = true) }
    }

    /** GitHub writes null for a value a release does not have (a release published without a title); optString makes "null" of it. */
    private fun JSONObject.stringOrEmpty(key: String): String = if (isNull(key)) "" else optString(key)

    /** GitHub writes "sha256:<64 hex digits>". Anything else leaves the APK unverifiable. */
    private fun sha256FromDigest(digest: String): String {
        val hex = digest.removePrefix(DIGEST_PREFIX)
        val valid = digest.startsWith(DIGEST_PREFIX) && hex.length == 64 && hex.all { it in '0'..'9' || it.lowercaseChar() in 'a'..'f' }
        return if (valid) hex.lowercase() else ""
    }
}
