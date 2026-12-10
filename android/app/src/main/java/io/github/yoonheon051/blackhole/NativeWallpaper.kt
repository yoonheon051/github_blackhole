package io.github.yoonheon051.blackhole

import android.view.Surface

/** C++ 엔진(app/src/main/cpp/wallpaper_engine.*)을 부르는 JNI 다리. handle = 엔진 하나 */
object NativeWallpaper {
    init {
        System.loadLibrary("blackhole")
    }

    @JvmStatic external fun nativeCreate(): Long
    @JvmStatic external fun nativeDestroy(handle: Long)
    /** null 이면 화면이 없어짐: 렌더 스레드가 화면을 다 놓을 때까지 기다렸다가 돌아옴 */
    @JvmStatic external fun nativeSetSurface(handle: Long, surface: Surface?)
    @JvmStatic external fun nativeSetVisible(handle: Long, visible: Boolean)
    /** 상태 JSON (langs, contrib, streak, idle_h, today, events). 읽지 못하면 false */
    @JvmStatic external fun nativeSetState(handle: Long, json: String): Boolean
    @JvmStatic external fun nativeSetOptions(
        handle: Long, fps: Int, effects: Boolean, renderScale: Float, centerY: Float, sizeOfWidth: Float,
    )
}
