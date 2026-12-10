package io.github.yoonheon051.blackhole

import android.content.Context
import org.json.JSONArray
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URI
import java.time.Instant
import java.time.LocalDate

/**
 * 깃허브 상태 받기.
 *
 * 폰에는 토큰을 두지 않고, 저장소의 Actions 가 6시간마다 output 브랜치에 올리는 공개 status.json 을 받음:
 *   https://raw.githubusercontent.com/<아이디>/github_blackhole/output/status.json
 *   { languages, contributions_7d, streak, idle_h, today, date, updated_at }
 * 이걸 C++ 쪽 상태 JSON(state_source.cpp 와 같은 모양)으로 바꿔서 넘김.
 * 받을 때마다 최근 7일 contribution 이 늘었으면 그만큼 '커밋' 사건으로 만들어서 빛 효과가 나게 함.
 */
class StatusRepository(context: Context) {
    private val prefs = Settings.prefs(context)
    private val appContext = context.applicationContext

    /** 마지막으로 받은 status.json (없으면 null) */
    fun cached(): JSONObject? = prefs.getString(KEY_STATUS, null)?.let { runCatching { JSONObject(it) }.getOrNull() }

    fun lastFetchMillis(): Long = prefs.getLong(KEY_FETCHED_AT, 0)

    /** 네트워크에서 새로 받음 (메인 스레드 말고 다른 스레드에서). 실패하면 예외 */
    fun fetch(): JSONObject {
        val login = Settings.login(appContext)
        require(LOGIN_RE.matches(login)) { "깃허브 아이디가 이상해요: $login" }
        val url = URI.create("https://raw.githubusercontent.com/$login/github_blackhole/output/status.json").toURL()
        val conn = url.openConnection() as HttpURLConnection
        try {
            conn.connectTimeout = 15_000
            conn.readTimeout = 15_000
            conn.setRequestProperty("Cache-Control", "no-cache")
            val code = conn.responseCode
            if (code != 200) error("status.json 을 받지 못함 (HTTP $code). 저장소를 포크하고 Actions 를 한 번 돌렸나요?")
            val text = conn.inputStream.bufferedReader().use { it.readText() }
            val status = JSONObject(text)
            remember(login, status)
            return status
        } finally {
            conn.disconnect()
        }
    }

    /** 새로 받은 값과 지난 값을 비교해서 사건을 만들어 둠 */
    private fun remember(login: String, status: JSONObject) {
        val e = prefs.edit()
        val prev = cached()
        val sameUser = prefs.getString(KEY_STATUS_LOGIN, null) == login
        if (prev != null && sameUser && prev.optString("updated_at") != status.optString("updated_at")) {
            val delta = status.optInt("contributions_7d") - prev.optInt("contributions_7d")
            if (delta > 0) {
                val seq = prefs.getLong(KEY_SEQ, 0) + 1
                e.putLong(KEY_SEQ, seq)
                e.putString(KEY_EVENT, JSONObject().put("seq", seq).put("kind", "commit").put("n", delta.coerceAtMost(5)).toString())
            }
        }
        e.putString(KEY_STATUS, status.toString())
        e.putString(KEY_STATUS_LOGIN, login)
        e.putLong(KEY_FETCHED_AT, System.currentTimeMillis())
        e.apply()
    }

    /** C++ 엔진에 넘길 상태 JSON. 받은 게 없으면 null (엔진은 기본 모습으로 그림) */
    fun stateJson(now: Instant = Instant.now()): String? {
        val st = cached() ?: return null
        val out = JSONObject()
        out.put("langs", st.optJSONObject("languages") ?: JSONObject())
        out.put("contrib", st.optInt("contributions_7d"))
        out.put("streak", st.optInt("streak"))
        // 마지막 활동 뒤 지난 시간: Actions 가 잰 값 + 그 뒤로 지난 시간 (폰에서 시간이 갈수록 원반이 식게)
        val updated = runCatching { Instant.parse(st.optString("updated_at")) }.getOrNull()
        if (st.has("idle_h") && updated != null) {
            val since = (now.epochSecond - updated.epochSecond).coerceAtLeast(0) / 3600.0
            out.put("idle_h", st.optDouble("idle_h") + since)
        }
        // 오늘 contribution 은 오늘 날짜일 때만
        if (st.optString("date") == LocalDate.now().toString()) out.put("today", st.optInt("today"))
        prefs.getString(KEY_EVENT, null)?.let { ev -> out.put("events", JSONArray().put(JSONObject(ev))) }
        return out.toString()
    }

    companion object {
        private const val KEY_STATUS = "status_json"
        private const val KEY_STATUS_LOGIN = "status_login"
        private const val KEY_FETCHED_AT = "status_fetched_at"
        private const val KEY_SEQ = "event_seq"
        private const val KEY_EVENT = "event_last"
        private val LOGIN_RE = Regex("^[A-Za-z0-9](?:[A-Za-z0-9-]{0,38})$")

        /** 이 시간보다 오래되면 다시 받음 (Actions 는 6시간마다 올림) */
        const val REFRESH_MILLIS = 30 * 60 * 1000L
    }
}
