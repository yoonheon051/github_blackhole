package io.github.yoonheon051.blackhole

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.SharedPreferences
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.service.wallpaper.WallpaperService
import android.util.Log
import android.view.SurfaceHolder
import java.util.concurrent.Executors

/**
 * 블랙홀 라이브 배경화면.
 * 그리기는 전부 C++ 렌더 스레드(NativeWallpaper)가 하고, 여기서는
 * 화면·보임 여부·설정·깃허브 상태를 넘겨주기만 함.
 */
class BlackholeWallpaperService : WallpaperService() {

    override fun onCreateEngine(): Engine = BlackholeEngine()

    inner class BlackholeEngine : Engine(), SharedPreferences.OnSharedPreferenceChangeListener {
        private val main = Handler(Looper.getMainLooper())
        private val io = Executors.newSingleThreadExecutor()
        private val repo = StatusRepository(this@BlackholeWallpaperService)
        private val prefs = Settings.prefs(this@BlackholeWallpaperService)
        private var handle = 0L
        private var visible = false
        private var fetching = false

        private val powerReceiver = object : BroadcastReceiver() {
            override fun onReceive(context: Context?, intent: Intent?) = applyOptions()
        }

        // 보이는 동안 주기적으로: 상태 다시 넘기기(식는 정도가 시간에 따라 바뀜) + 오래됐으면 새로 받기
        private val tick = object : Runnable {
            override fun run() {
                if (!visible || handle == 0L) return
                pushState()
                refreshIfStale()
                main.postDelayed(this, TICK_MILLIS)
            }
        }

        override fun onCreate(surfaceHolder: SurfaceHolder) {
            super.onCreate(surfaceHolder)
            handle = NativeWallpaper.nativeCreate()
            applyOptions()
            pushState()
            prefs.registerOnSharedPreferenceChangeListener(this)
            registerReceiver(powerReceiver, IntentFilter(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED))
        }

        override fun onDestroy() {
            main.removeCallbacks(tick)
            prefs.unregisterOnSharedPreferenceChangeListener(this)
            runCatching { unregisterReceiver(powerReceiver) }
            io.shutdownNow()
            if (handle != 0L) {
                NativeWallpaper.nativeDestroy(handle)
                handle = 0L
            }
            super.onDestroy()
        }

        override fun onSurfaceCreated(holder: SurfaceHolder) {
            super.onSurfaceCreated(holder)
            NativeWallpaper.nativeSetSurface(handle, holder.surface)
        }

        override fun onSurfaceDestroyed(holder: SurfaceHolder) {
            NativeWallpaper.nativeSetSurface(handle, null)   // 렌더 스레드가 화면을 놓을 때까지 기다림
            super.onSurfaceDestroyed(holder)
        }

        override fun onVisibilityChanged(isVisible: Boolean) {
            visible = isVisible
            NativeWallpaper.nativeSetVisible(handle, isVisible)
            main.removeCallbacks(tick)
            if (isVisible) tick.run()
        }

        override fun onSharedPreferenceChanged(p: SharedPreferences?, key: String?) {
            when (key) {
                Settings.KEY_LOGIN -> refresh()
                null -> { applyOptions(); pushState() }   // 설정 전체 지움
                else -> if (key.startsWith("status") || key.startsWith("event")) pushState() else applyOptions()
            }
        }

        private fun applyOptions() {
            if (handle == 0L) return
            val saver = (getSystemService(Context.POWER_SERVICE) as PowerManager).isPowerSaveMode
            NativeWallpaper.nativeSetOptions(
                handle,
                fps = if (saver) 15 else Settings.fps(prefs),
                effects = !saver && Settings.effects(prefs),
                renderScale = Settings.renderScale(prefs),
                centerY = Settings.centerY(prefs),
                sizeOfWidth = SIZE_OF_WIDTH,
            )
        }

        private fun pushState() {
            if (handle == 0L) return
            repo.stateJson()?.let { NativeWallpaper.nativeSetState(handle, it) }
        }

        private fun refreshIfStale() {
            if (System.currentTimeMillis() - repo.lastFetchMillis() > StatusRepository.REFRESH_MILLIS) refresh()
        }

        private fun refresh() {
            if (fetching) return
            fetching = true
            io.execute {
                try {
                    repo.fetch()   // 저장되면 onSharedPreferenceChanged → pushState
                } catch (e: Exception) {
                    Log.w(TAG, "status.json 받기 실패: ${e.message}")
                } finally {
                    main.post { fetching = false }
                }
            }
        }
    }

    companion object {
        private const val TAG = "blackhole"
        private const val TICK_MILLIS = 10 * 60 * 1000L
        /** 블랙홀 정사각형 한 변 = 화면 너비 × 이 값 (원반 선이 화면 양옆까지 뻗게. 폰 배경화면 이미지와 같은 느낌) */
        private const val SIZE_OF_WIDTH = 1.25f
    }
}
