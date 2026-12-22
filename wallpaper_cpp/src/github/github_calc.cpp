#include "github/github_calc.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <set>

#include "physics/constants.h"
#include "scene/palette.h"

namespace bh {

using namespace phys;

LangShares PickShares(const std::vector<std::pair<std::string, double>>& score) {
    // 언어 점수 → 섞을 언어와 비중 (합 1). 색을 아는 언어 중 비중 큰 MIX_TOP 개, 그중 MIX_MIN_SHARE 이상만.
    // 비중은 모르는 언어까지 합한 전체에 대해 잼 (모르는 언어가 대부분이면 작은 언어가 색을 차지하지 않게)
    std::vector<std::pair<std::string, double>> all, known;
    double tot = 0;
    for (const auto& kv : score) {
        if (!(kv.second > 0)) continue;
        all.push_back(kv);
        tot += kv.second;
        if (IsKnownLanguage(kv.first)) known.push_back(kv);
    }
    if (tot <= 0) return {};
    const auto byScore = [](const auto& a, const auto& b) { return a.second > b.second; };
    std::stable_sort(all.begin(), all.end(), byScore);
    std::stable_sort(known.begin(), known.end(), byScore);
    if (known.size() > static_cast<size_t>(MIX_TOP)) known.resize(MIX_TOP);
    std::vector<std::pair<std::string, double>> keep;
    for (const auto& kv : known) {
        if (kv.second / tot >= MIX_MIN_SHARE) keep.push_back(kv);
    }
    if (keep.empty()) keep.push_back(all.front());   // 모르는 언어면 기본색(주황)으로 그려짐
    double s = 0;
    for (const auto& kv : keep) s += kv.second;
    LangShares out;
    for (const auto& kv : keep) out.emplace_back(kv.first, static_cast<float>(kv.second / s));
    return out;
}

void StreakAndIdle(const std::vector<DayCount>& calendar, int today, double nowUnix, int& streak, float& idleH) {
    // 오늘 아직 안 했어도 어제까지 이어졌으면 스트릭은 살아 있는 것으로 봄
    std::set<int> active;
    for (const auto& dc : calendar) {
        if (dc.count > 0) active.insert(dc.day);
    }
    streak = 0;
    if (active.empty()) {
        idleH = static_cast<float>(COOL_FULL_H);
        return;
    }
    int day = active.count(today) ? today : today - 1;
    while (active.count(day)) {
        ++streak;
        --day;
    }
    const int last = *active.rbegin();
    if (last >= today) {
        idleH = 0;
        return;
    }
    // 마지막 활동한 날이 끝난 때(그다음 날 0시, 로컬 시각)부터 셈
    int y;
    unsigned m, d;
    CivilFromDays(last + 1, y, m, d);
    std::tm tm{};
    tm.tm_year = y - 1900;
    tm.tm_mon = static_cast<int>(m) - 1;
    tm.tm_mday = static_cast<int>(d);
    tm.tm_isdst = -1;
    idleH = static_cast<float>(std::max((nowUnix - static_cast<double>(std::mktime(&tm))) / 3600.0, 0.0));
}

double UnixNow() { return static_cast<double>(std::time(nullptr)); }

std::string IsoUtc(double unixSec) {
    const int64_t t = static_cast<int64_t>(std::floor(unixSec));
    const int64_t day = (t >= 0 ? t : t - 86399) / 86400, sec = t - day * 86400;
    int y;
    unsigned m, d;
    CivilFromDays(static_cast<int>(day), y, m, d);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02uT%02d:%02d:%02dZ", y, m, d, static_cast<int>(sec / 3600),
                  static_cast<int>(sec / 60 % 60), static_cast<int>(sec % 60));
    return buf;
}

// "2026-12-10T08:00:00Z" → 유닉스 초 (못 읽으면 nullopt). 시간대 없이 UTC 로 봄 (깃허브 응답은 모두 Z)
std::optional<double> ParseIsoUtc(const std::string& s) {
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &se) != 6) return std::nullopt;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || se < 0 || se > 60) {
        return std::nullopt;
    }
    return static_cast<double>(DaysFromCivil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d))) * 86400.0 +
           h * 3600.0 + mi * 60.0 + se;
}

// 달력 날짜 ↔ 1970-01-01 부터 센 날 수 (Howard Hinnant 의 days_from_civil)
int DaysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

void CivilFromDays(int z, int& y, unsigned& m, unsigned& d) {
    z += 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    y = static_cast<int>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = mp < 10 ? mp + 3 : mp - 9;
    y += m <= 2;
}

int LocalToday() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return DaysFromCivil(tm.tm_year + 1900, static_cast<unsigned>(tm.tm_mon + 1), static_cast<unsigned>(tm.tm_mday));
}

std::string DayToIso(int day) {
    int y;
    unsigned m, d;
    CivilFromDays(day, y, m, d);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u", y, m, d);
    return buf;
}

std::optional<int> IsoToDay(const std::string& s) {
    int y = 0, m = 0, d = 0;
    if (std::sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31) return std::nullopt;
    return DaysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
}

std::string JsonQuote(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            o += '\\';
            o += static_cast<char>(c);
        } else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof(b), "\\u%04x", c);
            o += b;
        } else {
            o += static_cast<char>(c);
        }
    }
    return o + "\"";
}

std::string StateToJson(const GithubState& s, double savedAtUnix) {
    char buf[256];
    std::string js = "{\"langs\": {";
    for (size_t i = 0; i < s.langs.size(); ++i) {
        std::snprintf(buf, sizeof(buf), "%s%s: %.17g", i ? ", " : "", JsonQuote(s.langs[i].first).c_str(),
                      static_cast<double>(s.langs[i].second));
        js += buf;
    }
    std::snprintf(buf, sizeof(buf),
                  "}, \"contrib\": %d, \"streak\": %d, \"idle_h\": %.6f, \"today\": %d, \"date\": \"%s\", "
                  "\"saved_at\": %.3f",
                  s.contrib, s.streak, static_cast<double>(s.idleH), s.today, DayToIso(LocalToday()).c_str(),
                  savedAtUnix);
    js += buf;
    if (!s.calendar.empty()) {   // 은하수 띠 (C++ 판만 씀. 다른 판은 이 두 값을 모른 척함)
        js += ", \"calendar_start\": \"" + DayToIso(s.calendarStart) + "\", \"calendar\": [";
        for (size_t i = 0; i < s.calendar.size(); ++i) js += (i ? "," : "") + std::to_string(s.calendar[i]);
        js += "]";
    }
    if (s.branches >= 0) js += ", \"branches\": " + std::to_string(s.branches);   // 소행성대 (C++ 판만 씀)
    if (!s.repos.empty()) {   // S별 (C++ 판만 씀)
        js += ", \"repos\": [";
        for (size_t i = 0; i < s.repos.size(); ++i) {
            js += std::string(i ? ", " : "") + "{\"name\": " + JsonQuote(s.repos[i].name) + ", \"lang\": " +
                  JsonQuote(s.repos[i].lang) + ", \"n\": " + std::to_string(s.repos[i].n) + "}";
        }
        js += "]";
    }
    return js + "}";
}

}  // namespace bh
