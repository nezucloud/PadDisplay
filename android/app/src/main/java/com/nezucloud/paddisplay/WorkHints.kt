// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import android.content.Context
import android.os.Build
import android.os.PerformanceHintManager
import android.os.Process
import android.util.Log

/**
 * Tells Android how long the threads that every frame passes through should take, and how long they took. It then runs them on
 * faster cores at a higher clock (Android 12 and later, and only where the chip maker supports it). Without it Android looks at
 * the load, which is small: a few busy milliseconds per frame, with a pause after each.
 */
class WorkHints(context: Context) {

    /** One thread's. [took] and [close] may be called from any thread. */
    interface Hint {
        fun took(workNs: Long)
        fun close()
    }

    private val manager = if (Build.VERSION.SDK_INT >= 31) context.getSystemService(PerformanceHintManager::class.java) else null

    /** For the calling thread, whose work per frame should take [targetNs]. Null where Android has no such thing. */
    fun forThisThread(targetNs: Long): Hint? {
        if (Build.VERSION.SDK_INT < 31) return null
        val session = manager?.createHintSession(intArrayOf(Process.myTid()), targetNs)
        Log.i("PadHints", "${Thread.currentThread().name}: ${if (session != null) "faster cores asked for" else "not supported"}")
        if (session == null) return null
        return object : Hint {
            override fun took(workNs: Long) {
                if (workNs > 0) session.reportActualWorkDuration(workNs) // Android throws for anything else
            }

            override fun close() = session.close()
        }
    }
}
