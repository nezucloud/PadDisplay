// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL

/** Which addresses the update code opens or fetches. They come from the network, so each is checked before use. */
internal object UpdateUrls {
    private const val GITHUB = "https://github.com/"
    private const val DEBUG_SERVER = "http://127.0.0.1:"

    /** A release page, or an APK link (github.com sends the download on to GitHub's file host). */
    fun isOnGitHub(url: String) = url.startsWith(GITHUB)

    /** A debug build's test server on this tablet, reached through adb reverse. */
    fun isDebugServer(url: String, debuggable: Boolean) = debuggable && url.startsWith(DEBUG_SERVER)
}

/** The update check's and the APK download's one kind of request. Worker threads only: it waits on the network. */
internal object UpdateHttp {

    /** An open GET that answered 200; the caller disconnects it. Anything else is an [IOException] that says what happened. */
    fun get(url: String, appVersion: String, headers: Map<String, String> = emptyMap()): HttpURLConnection {
        val connection = URL(url).openConnection() as HttpURLConnection
        try {
            connection.connectTimeout = 10_000 // a dead network ends the check soon
            connection.readTimeout = 30_000
            connection.setRequestProperty("User-Agent", "PadDisplay-Android/$appVersion") // the version and nothing about the user
            headers.forEach(connection::setRequestProperty)
            if (connection.responseCode != 200) throw IOException("${connection.url.host} answered ${connection.responseCode}")
            return connection
        } catch (e: IOException) {
            connection.disconnect()
            throw e
        }
    }
}
