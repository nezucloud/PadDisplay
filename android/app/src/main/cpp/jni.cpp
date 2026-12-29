// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
// What InstantDisplay.kt calls.
#include "instant_display.h"

#include <android/native_window_jni.h>
#include <jni.h>

namespace
{

    JavaVM *vm = nullptr;

    // The Kotlin object, called on the drawing thread for every frame. That thread stays attached to Java until it ends.
    class DrawnListener
    {
    public:
        DrawnListener(JNIEnv *env, jobject listener)
            : listener_(env->NewGlobalRef(listener)), onDrawn_(env->GetMethodID(env->GetObjectClass(listener), "onDrawn", "(JJ)V")),
              onPatchDrawn_(env->GetMethodID(env->GetObjectClass(listener), "onPatchDrawn", "(JJJ)V")) {}

        void PatchDrawn(int64_t ptsUs, int64_t arrivedNs, int64_t drawnNs) const { ThisThread()->CallVoidMethod(listener_, onPatchDrawn_, jlong(ptsUs), jlong(arrivedNs), jlong(drawnNs)); }
        void FrameDrawn(int64_t ptsUs, int64_t drawnNs) const { ThisThread()->CallVoidMethod(listener_, onDrawn_, jlong(ptsUs), jlong(drawnNs)); }
        void Release(JNIEnv *env) const { env->DeleteGlobalRef(listener_); }

    private:
        struct Attachment
        {
            JNIEnv *env = nullptr;
            Attachment() { vm->AttachCurrentThread(&env, nullptr); }
            ~Attachment() { vm->DetachCurrentThread(); }
        };

        static JNIEnv *ThisThread()
        {
            thread_local Attachment attachment;
            return attachment.env;
        }

        jobject listener_;
        jmethodID onDrawn_, onPatchDrawn_;
    };

    struct Handle
    {
        DrawnListener listener;
        std::unique_ptr<pad::InstantDisplay> display;
    };

    Handle *From(jlong handle) { return reinterpret_cast<Handle *>(handle); }

    void Destroy(JNIEnv *env, Handle *handle)
    {
        handle->display.reset(); // ends the thread that calls the listener
        handle->listener.Release(env);
        delete handle;
    }

} // namespace

#define PAD_JNI(type, name) extern "C" JNIEXPORT type JNICALL Java_com_nezucloud_paddisplay_InstantDisplay_##name

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *loadedBy, void *)
{
    vm = loadedBy;
    return JNI_VERSION_1_6;
}

PAD_JNI(jlong, create)
(JNIEnv *env, jobject self, jobject screen, jint width, jint height, jint rotation, jint refreshHz, jstring upscaleShader, jboolean stayReady)
{
    ANativeWindow *window = ANativeWindow_fromSurface(env, screen);
    if (!window)
        return 0;
    pad::InstantDisplay::Setup setup{window, width, height, rotation, refreshHz, {}, stayReady != JNI_FALSE};
    if (upscaleShader)
    {
        const char *text = env->GetStringUTFChars(upscaleShader, nullptr);
        setup.upscaleShader = text;
        env->ReleaseStringUTFChars(upscaleShader, text);
    }
    auto *handle = new Handle{DrawnListener(env, self), nullptr};
    pad::InstantDisplay::Listener listener{
        [handle](int64_t ptsUs, int64_t drawnNs)
        { handle->listener.FrameDrawn(ptsUs, drawnNs); },
        [handle](int64_t ptsUs, int64_t arrivedNs, int64_t drawnNs)
        { handle->listener.PatchDrawn(ptsUs, arrivedNs, drawnNs); }};
    handle->display = std::make_unique<pad::InstantDisplay>(std::move(setup), std::move(listener));
    ANativeWindow_release(window); // the display keeps its own reference
    if (handle->display->Start())
        return reinterpret_cast<jlong>(handle);
    Destroy(env, handle);
    return 0;
}

PAD_JNI(jobject, decoderSurface)
(JNIEnv *env, jobject, jlong handle) { return ANativeWindow_toSurface(env, From(handle)->display->DecoderWindow()); }

PAD_JNI(void, setView)
(JNIEnv *, jobject, jlong handle, jint width, jint height, jint rotation) { From(handle)->display->SetView(width, height, rotation); }

PAD_JNI(void, expectFrame)
(JNIEnv *, jobject, jlong handle) { From(handle)->display->ExpectFrame(); }

PAD_JNI(void, restart)
(JNIEnv *, jobject, jlong handle) { From(handle)->display->Restart(); }

PAD_JNI(void, addPatch)
(JNIEnv *env, jobject, jlong handle, jbyteArray payload, jint length, jboolean isMove)
{
    std::vector<uint8_t> copy(size_t(length), 0);
    env->GetByteArrayRegion(payload, 0, length, reinterpret_cast<jbyte *>(copy.data()));
    From(handle)->display->AddPatch(std::move(copy), isMove);
}

PAD_JNI(void, destroy)
(JNIEnv *env, jobject, jlong handle) { Destroy(env, From(handle)); }
