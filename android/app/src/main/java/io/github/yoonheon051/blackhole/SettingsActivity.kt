package io.github.yoonheon051.blackhole

import android.app.Activity
import android.app.WallpaperManager
import android.content.ComponentName
import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.text.InputType
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.RadioButton
import android.widget.RadioGroup
import android.widget.ScrollView
import android.widget.SeekBar
import android.widget.TextView
import android.widget.Toast
import java.text.DateFormat
import java.util.Date
import java.util.concurrent.Executors

/** 설정 화면 (앱 아이콘을 누르거나, 배경화면 고르기 화면의 '설정'). 레이아웃 파일 없이 코드로 만듦 */
class SettingsActivity : Activity() {
    private val io = Executors.newSingleThreadExecutor()
    private lateinit var statusText: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = Settings.prefs(this)
        val repo = StatusRepository(this)
        val pad = (16 * resources.displayMetrics.density).toInt()

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(pad, pad, pad, pad)
        }
        fun label(text: Int) = TextView(this).apply {
            setText(text)
            setPadding(0, pad, 0, pad / 3)
            setTextColor(Color.GRAY)
        }

        root.addView(TextView(this).apply {
            setText(R.string.settings_intro)
            setPadding(0, 0, 0, pad / 2)
        })

        // 깃허브 아이디
        root.addView(label(R.string.label_login))
        val login = EditText(this).apply {
            setText(prefs.getString(Settings.KEY_LOGIN, null) ?: getString(R.string.default_login))
            inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            isSingleLine = true
        }
        root.addView(login)
        statusText = TextView(this).apply { setPadding(0, pad / 3, 0, 0) }
        root.addView(statusText)
        root.addView(Button(this).apply {
            setText(R.string.button_refresh)
            setOnClickListener {
                prefs.edit().putString(Settings.KEY_LOGIN, login.text.toString().trim()).apply()
                fetch(repo)
            }
        })

        // 화질
        root.addView(label(R.string.label_quality))
        val quality = RadioGroup(this)
        val options = listOf("light" to R.string.quality_light, "normal" to R.string.quality_normal, "sharp" to R.string.quality_sharp)
        val current = prefs.getString(Settings.KEY_QUALITY, "normal")
        options.forEach { (key, text) ->
            quality.addView(RadioButton(this).apply {
                id = View.generateViewId()
                tag = key
                setText(text)
                isChecked = key == current
            })
        }
        quality.setOnCheckedChangeListener { g, id ->
            val key = g.findViewById<View>(id)?.tag as? String ?: return@setOnCheckedChangeListener
            prefs.edit().putString(Settings.KEY_QUALITY, key).apply()
        }
        root.addView(quality)

        // 부드러움 (fps)
        root.addView(CheckBox(this).apply {
            setText(R.string.label_smooth)
            isChecked = Settings.fps(prefs) >= 30
            setOnCheckedChangeListener { _, on -> prefs.edit().putInt(Settings.KEY_FPS, if (on) 30 else 20).apply() }
        })
        // 사건 효과
        root.addView(CheckBox(this).apply {
            setText(R.string.label_effects)
            isChecked = Settings.effects(prefs)
            setOnCheckedChangeListener { _, on -> prefs.edit().putBoolean(Settings.KEY_EFFECTS, on).apply() }
        })

        // 블랙홀 높이
        root.addView(label(R.string.label_position))
        root.addView(SeekBar(this).apply {
            max = 50
            progress = (prefs.getInt(Settings.KEY_POSITION, 60) - 30).coerceIn(0, 50)
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(s: SeekBar?, p: Int, fromUser: Boolean) {}
                override fun onStartTrackingTouch(s: SeekBar?) {}
                override fun onStopTrackingTouch(s: SeekBar) {
                    prefs.edit().putInt(Settings.KEY_POSITION, s.progress + 30).apply()
                }
            })
        })

        // 배경화면으로 설정
        root.addView(Button(this).apply {
            setText(R.string.button_apply)
            setOnClickListener {
                prefs.edit().putString(Settings.KEY_LOGIN, login.text.toString().trim()).apply()
                val intent = Intent(WallpaperManager.ACTION_CHANGE_LIVE_WALLPAPER).putExtra(
                    WallpaperManager.EXTRA_LIVE_WALLPAPER_COMPONENT,
                    ComponentName(this@SettingsActivity, BlackholeWallpaperService::class.java),
                )
                runCatching { startActivity(intent) }.onFailure {
                    startActivity(Intent(WallpaperManager.ACTION_LIVE_WALLPAPER_CHOOSER))
                }
            }
        }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT).apply {
            topMargin = pad
            gravity = Gravity.CENTER_HORIZONTAL
        })

        setContentView(ScrollView(this).apply { addView(root) })
        showStatus(repo)
        if (repo.cached() == null) fetch(repo)
    }

    override fun onDestroy() {
        io.shutdownNow()
        super.onDestroy()
    }

    private fun fetch(repo: StatusRepository) {
        statusText.setText(R.string.status_fetching)
        io.execute {
            val err = runCatching { repo.fetch() }.exceptionOrNull()
            runOnUiThread {
                if (isFinishing) return@runOnUiThread
                showStatus(repo)
                if (err != null) Toast.makeText(this, err.message ?: err.toString(), Toast.LENGTH_LONG).show()
            }
        }
    }

    private fun showStatus(repo: StatusRepository) {
        val st = repo.cached()
        if (st == null) {
            statusText.setText(R.string.status_none)
            return
        }
        val langs = st.optString("languages_text").ifEmpty { "-" }
        val updated = runCatching { Date(java.time.Instant.parse(st.optString("updated_at")).toEpochMilli()) }.getOrNull()
        statusText.text = getString(
            R.string.status_line,
            langs,
            st.optInt("contributions_7d"),
            st.optInt("streak"),
            updated?.let { DateFormat.getDateTimeInstance(DateFormat.SHORT, DateFormat.SHORT).format(it) } ?: "?",
        )
    }
}
