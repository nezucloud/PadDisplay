// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
package com.nezucloud.paddisplay

import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.xmlpull.v1.XmlPullParser

/**
 * Targeting Android 16 changes Back and the landscape lock unless the manifest says no, and only a device shows the loss.
 * Read from the packaged manifest: Robolectric runs Android 14, where both are off anyway.
 */
@RunWith(RobolectricTestRunner::class)
class Android16OptOutsTest {

    private companion object {
        const val ANDROID = "http://schemas.android.com/apk/res/android"
    }

    /** The value of [attribute] on the first [tag] for which [wanted] holds, or null. */
    private fun manifestValue(tag: String, attribute: String, wanted: (XmlPullParser) -> Boolean = { true }): String? {
        RuntimeEnvironment.getApplication().assets.openXmlResourceParser("AndroidManifest.xml").use { xml ->
            while (xml.next() != XmlPullParser.END_DOCUMENT) {
                if (xml.eventType == XmlPullParser.START_TAG && xml.name == tag && wanted(xml)) return xml.getAttributeValue(ANDROID, attribute)
            }
        }
        return null
    }

    @Test
    fun `back is still a key event`() {
        assertEquals("false", manifestValue("application", "enableOnBackInvokedCallback"))
    }

    @Test
    fun `the picture stays in landscape on tablets`() {
        val optOut = manifestValue("property", "value") { xml ->
            xml.getAttributeValue(ANDROID, "name") == "android.window.PROPERTY_COMPAT_ALLOW_RESTRICTED_RESIZABILITY"
        }
        assertEquals("true", optOut)
    }
}
