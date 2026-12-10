package io.github.yoonheon051.blackhole

import android.content.Context
import android.content.SharedPreferences

/** 사용자 설정 (설정 화면에서 바꾸고, 배경화면이 바로 따라감) */
object Settings {
    const val PREFS = "blackhole"
    const val KEY_LOGIN = "login"
    const val KEY_QUALITY = "quality"     // light / normal / sharp
    const val KEY_EFFECTS = "effects"
    const val KEY_FPS = "fps"
    const val KEY_POSITION = "position"   // 블랙홀 높이 (0~100, 위에서부터 %)

    fun prefs(context: Context): SharedPreferences =
        context.applicationContext.getSharedPreferences(PREFS, Context.MODE_PRIVATE)

    fun login(context: Context): String =
        prefs(context).getString(KEY_LOGIN, null)?.trim().orEmpty()
            .ifEmpty { context.getString(R.string.default_login) }

    /** 화면 대비 실제로 그리는 해상도. 작을수록 배터리를 덜 씀 */
    fun renderScale(p: SharedPreferences): Float = when (p.getString(KEY_QUALITY, "normal")) {
        "light" -> 0.45f
        "sharp" -> 0.8f
        else -> 0.6f
    }

    fun fps(p: SharedPreferences): Int = p.getInt(KEY_FPS, 30)
    fun effects(p: SharedPreferences): Boolean = p.getBoolean(KEY_EFFECTS, true)
    fun centerY(p: SharedPreferences): Float = p.getInt(KEY_POSITION, 60).coerceIn(30, 80) / 100f
}
