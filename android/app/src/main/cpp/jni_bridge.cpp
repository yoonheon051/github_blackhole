// Kotlin NativeWallpaper ↔ C++ WallpaperEngine
#include <jni.h>

#include <android/native_window_jni.h>

#include <string>

#include "wallpaper_engine.h"

namespace {

bh::WallpaperEngine* Engine(jlong h) { return reinterpret_cast<bh::WallpaperEngine*>(h); }

}  // namespace

#define BH_JNI(ret, name) extern "C" JNIEXPORT ret JNICALL Java_io_github_yoonheon051_blackhole_NativeWallpaper_##name

BH_JNI(jlong, nativeCreate)(JNIEnv*, jclass) { return reinterpret_cast<jlong>(new bh::WallpaperEngine()); }

BH_JNI(void, nativeDestroy)(JNIEnv*, jclass, jlong h) { delete Engine(h); }

BH_JNI(void, nativeSetSurface)(JNIEnv* env, jclass, jlong h, jobject surface) {
    if (!surface) {
        Engine(h)->SetWindow(nullptr);
        return;
    }
    ANativeWindow* w = ANativeWindow_fromSurface(env, surface);
    Engine(h)->SetWindow(w);   // 엔진이 따로 붙잡음
    if (w) ANativeWindow_release(w);
}

BH_JNI(void, nativeSetVisible)(JNIEnv*, jclass, jlong h, jboolean visible) { Engine(h)->SetVisible(visible); }

BH_JNI(jboolean, nativeSetState)(JNIEnv* env, jclass, jlong h, jstring json) {
    const char* s = env->GetStringUTFChars(json, nullptr);
    if (!s) return JNI_FALSE;
    const std::string text(s);
    env->ReleaseStringUTFChars(json, s);
    return Engine(h)->SetStateJson(text) ? JNI_TRUE : JNI_FALSE;
}

BH_JNI(void, nativeSetOptions)(JNIEnv*, jclass, jlong h, jint fps, jboolean effects, jfloat renderScale,
                               jfloat centerY, jfloat sizeOfWidth) {
    bh::EngineOptions o;
    o.fps = fps;
    o.effects = effects;
    o.renderScale = renderScale;
    o.centerY = centerY;
    o.sizeOfWidth = sizeOfWidth;
    Engine(h)->SetOptions(o);
}
