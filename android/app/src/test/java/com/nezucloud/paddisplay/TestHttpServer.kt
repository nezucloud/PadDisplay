// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import java.io.BufferedReader
import java.io.Closeable
import java.io.IOException
import java.io.InputStreamReader
import java.net.InetAddress
import java.net.ServerSocket

/**
 * A web server on this machine for the update code's real requests: one answer, the same to every request. (The JDK's
 * HttpServer is not on an Android test's class path.)
 */
class TestHttpServer : Closeable {

    private val socket = ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"))
    @Volatile private var status = 404
    @Volatile private var body = ""

    /** http://127.0.0.1:<port>, the address a debug build accepts as its test server. */
    val url = "http://127.0.0.1:${socket.localPort}"

    init {
        Thread({ serve() }, "TestHttpServer").start()
    }

    fun answer(status: Int, body: String) {
        this.status = status
        this.body = body
    }

    override fun close() = socket.close()

    private fun serve() {
        while (!socket.isClosed) {
            val client = try { socket.accept() } catch (e: IOException) { return }
            client.use {
                val request = BufferedReader(InputStreamReader(it.getInputStream()))
                while (!request.readLine().isNullOrEmpty()) Unit // the request line and headers
                val bytes = body.toByteArray()
                it.getOutputStream().apply {
                    write("HTTP/1.1 $status X\r\nContent-Length: ${bytes.size}\r\nConnection: close\r\n\r\n".toByteArray())
                    write(bytes)
                    flush()
                }
            }
        }
    }
}
