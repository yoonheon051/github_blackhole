#include "github/triggers.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <map>

#include "common/log.h"

namespace bh {
namespace {

// triggers.py 설정값
constexpr int CONTRIB_DAYS = 7;
constexpr double GITHUB_POLL_S = 15 * 60;
constexpr double GITHUB_DAYS = 14;
constexpr size_t MIX_TOP = 3;
constexpr double MIX_MIN_SHARE = 0.12;
constexpr double WATCH_POLL_S = 60;
constexpr int WATCH_REPOS = 10;
constexpr float COOL_FULL_H = 24 * 7;
constexpr double REFRESH_AFTER_EVENT_S = 45;
constexpr size_t KEEP_EVENTS = 50;

double UnixNow() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    const unsigned long long t = (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    return static_cast<double>(t) / 1e7 - 11644473600.0;
}

double Seconds() { return static_cast<double>(GetTickCount64()) / 1000.0; }

std::string IsoUtc(double unix) {
    const std::time_t t = static_cast<std::time_t>(unix);
    std::tm tm{};
    gmtime_s(&tm, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

// "2026-12-10T08:00:00Z" → 유닉스 초 (못 읽으면 nullopt)
std::optional<double> ParseIsoUtc(const std::string& s) {
    std::tm tm{};
    if (sscanf_s(s.c_str(), "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min,
                    &tm.tm_sec) != 6) {
        return std::nullopt;
    }
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    const std::time_t t = _mkgmtime(&tm);
    if (t == -1) return std::nullopt;
    return static_cast<double>(t);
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

std::wstring StateFilePath() {
    wchar_t buf[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    return std::wstring(buf) + L"\\github_blackhole\\state.json";
}

std::string JsonStr(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += static_cast<char>(c);
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof(b), "\\u%04x", c);
            o += b;
        } else o += static_cast<char>(c);
    }
    return o + "\"";
}

const json::Value* Path(const json::Value* v, std::initializer_list<const char*> keys) {
    for (const char* k : keys) {
        if (!v) return nullptr;
        v = v->Get(k);
    }
    return v;
}

bool IsArray(const std::optional<json::Value>& v) { return v && v->type == json::Value::Type::Array; }

std::string LoginOf(const json::Value& c, const char* who) {
    const json::Value* u = c.Get(who);
    return u ? u->Str("login") : std::string();
}

std::string NumKey(const char* prefix, const json::Value& v, const char* key) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%s%.0f", prefix, v.Num(key, -1));
    return buf;
}

}  // namespace

// ---------------- triggers.py 계산 ----------------
LangShares PickShares(const std::vector<std::pair<std::string, double>>& score) {
    // 언어 점수 → 섞을 언어와 비중 (합 1). 비중 큰 MIX_TOP 개 중 MIX_MIN_SHARE 이상만
    std::vector<std::pair<std::string, double>> known;
    for (const auto& kv : score) {
        if (IsKnownLanguage(kv.first) && kv.second > 0) known.push_back(kv);
    }
    if (known.empty()) known = score;
    double tot = 0;
    for (const auto& kv : known) tot += kv.second;
    if (tot <= 0) return {};
    std::stable_sort(known.begin(), known.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    if (known.size() > MIX_TOP) known.resize(MIX_TOP);
    std::vector<std::pair<std::string, double>> keep;
    for (const auto& kv : known) {
        if (kv.second / tot >= MIX_MIN_SHARE) keep.push_back(kv);
    }
    if (keep.empty()) keep.push_back(known.front());
    double s = 0;
    for (const auto& kv : keep) s += kv.second;
    LangShares out;
    for (const auto& kv : keep) out.emplace_back(kv.first, static_cast<float>(kv.second / s));
    return out;
}

int LocalToday() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return DaysFromCivil(st.wYear, st.wMonth, st.wDay);
}

std::string DayToIso(int day) {
    int y;
    unsigned m, d;
    CivilFromDays(day, y, m, d);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d-%02u-%02u", y, m, d);
    return buf;
}

std::optional<int> IsoToDay(const std::string& s) {
    int y = 0, m = 0, d = 0;
    if (sscanf_s(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31) return std::nullopt;
    return DaysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
}

void StreakAndIdle(const std::vector<DayCount>& calendar, int today, double nowUnix, int& streak, float& idleH) {
    // 오늘 아직 안 했어도 어제까지 이어졌으면 스트릭은 살아 있는 것으로 봄 (triggers.py streak_and_idle)
    std::set<int> active;
    for (const auto& dc : calendar) {
        if (dc.count > 0) active.insert(dc.day);
    }
    streak = 0;
    if (active.empty()) {
        idleH = COOL_FULL_H;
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
    const double end = static_cast<double>(std::mktime(&tm));
    idleH = static_cast<float>(std::max((nowUnix - end) / 3600.0, 0.0));
}

// ---------------- 트리거 ----------------
GithubTriggers::GithubTriggers(const GithubState& initial, const TriggerOverrides& fixed) : fixed_(fixed) {
    state_ = initial;
    state_.events.clear();
    if (fixed_.langs) state_.langs = *fixed_.langs;
    if (fixed_.contrib) state_.contrib = *fixed_.contrib;
    if (fixed_.streak) state_.streak = *fixed_.streak;
    if (fixed_.idleH) state_.idleH = *fixed_.idleH;
    if (fixed_.today) state_.today = *fixed_.today;
    startedUnix_ = static_cast<long long>(UnixNow());
    seq_ = static_cast<long long>(UnixNow() * 1000);
    wake_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

GithubTriggers::~GithubTriggers() {
    stop_ = true;
    if (wake_) SetEvent(wake_);
    if (worker_.joinable()) worker_.join();
    if (wake_) CloseHandle(wake_);
}

void GithubTriggers::Start() {
    worker_ = std::thread([this] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
        Run();
    });
}

bool GithubTriggers::Poll(GithubState& out) {
    std::lock_guard lock(mu_);
    if (version_ == seenVersion_) return false;
    seenVersion_ = version_;
    out = state_;
    out.error = ErrorText();
    return true;
}

std::vector<GithubEvent> GithubTriggers::TakeEvents() {
    std::lock_guard lock(mu_);
    std::vector<GithubEvent> out;
    out.swap(events_);
    return out;
}

std::string GithubTriggers::ErrorText() const {
    if (errMain_.empty()) return errWatch_;
    if (errWatch_.empty()) return errMain_;
    return errMain_ + "; " + errWatch_;
}

void GithubTriggers::Run() {
    // 가짜 사건 (triggers.py _demo_loop): 커밋 몇 개 → 머지 → 커밋 → 릴리스 를 계속 반복
    struct DemoStep {
        double wait;
        const char* kind;
        int n;
    };
    static constexpr DemoStep kDemo[] = {{3, "commit", 3}, {7, "merge", 1}, {6, "commit", 1},
                                         {5, "commit", 6}, {9, "release", 1}, {8, nullptr, 0}};
    size_t demoIdx = 0;
    double nextMain = Seconds(), nextWatch = nextMain, nextDemo = nextMain + kDemo[0].wait;

    while (!stop_) {
        double now = Seconds();
        if (now >= nextMain || (refreshAt_ >= 0 && now >= refreshAt_)) {
            MainCheck();
            now = Seconds();
            nextMain = now + GITHUB_POLL_S;
            refreshAt_ = -1;
        }
        if (stop_) break;
        if (fixed_.demo) {
            if (now >= nextDemo) {
                const DemoStep& s = kDemo[demoIdx];
                if (s.kind) Push(s.kind, s.n);
                demoIdx = (demoIdx + 1) % std::size(kDemo);
                nextDemo += kDemo[demoIdx].wait;
                if (nextDemo < now) nextDemo = now + kDemo[demoIdx].wait;   // 오래 잠들었다 깬 뒤
            }
        } else if (now >= nextWatch) {
            WatchPoll();
            now = Seconds();
            nextWatch = now + WATCH_POLL_S;
        }
        double next = std::min(nextMain, fixed_.demo ? nextDemo : nextWatch);
        if (refreshAt_ >= 0) next = std::min(next, refreshAt_);
        const double wait = std::clamp(next - Seconds(), 0.0, 3600.0);
        WaitForSingleObject(wake_, static_cast<DWORD>(wait * 1000) + 1);
    }
}

void GithubTriggers::MainCheck() {
    std::vector<std::string> errs;
    std::string err;
    const double now = UnixNow();

    std::optional<int> contrib;
    if (!fixed_.contrib) {
        // 최근 7일 contribution 수 (잔디 칸에 찍히는 것과 같은 기준)
        static const char* kQuery =
            "query($from: DateTime!, $to: DateTime!) { viewer { contributionsCollection(from: $from, to: $to) "
            "{ contributionCalendar { totalContributions } } } }";
        const auto d = client_.Graphql(kQuery, {{"from", IsoUtc(now - CONTRIB_DAYS * 86400.0)}, {"to", IsoUtc(now)}}, err);
        const json::Value* total =
            d ? Path(&*d, {"data", "viewer", "contributionsCollection", "contributionCalendar", "totalContributions"})
              : nullptr;
        if (total && total->type == json::Value::Type::Number) contrib = static_cast<int>(total->num);
        else errs.push_back("contribution 확인 실패: " + (err.empty() ? std::string("응답 모양이 다름") : err));
    }

    std::optional<LangShares> langs;
    if (!fixed_.langs) {
        // 최근 푸시한 저장소들의 주 언어별 비중 (최근일수록 큰 가중치)
        err.clear();
        const auto repos = client_.Api("user/repos?sort=pushed&per_page=20", err);
        if (IsArray(repos)) {
            std::vector<std::pair<std::string, double>> score;
            for (const auto& repo : repos->arr) {
                const std::string lang = repo.Str("language");
                const auto pushed = ParseIsoUtc(repo.Str("pushed_at"));
                if (lang.empty() || !pushed) continue;
                const double age = (now - *pushed) / 86400.0;
                if (age > GITHUB_DAYS) continue;
                auto it = std::find_if(score.begin(), score.end(), [&](const auto& kv) { return kv.first == lang; });
                if (it == score.end()) score.emplace_back(lang, std::exp(-age / 3));
                else it->second += std::exp(-age / 3);
            }
            LangShares shares = PickShares(score);
            if (!shares.empty()) langs = std::move(shares);
        } else {
            errs.push_back("언어 확인 실패: " + (err.empty() ? std::string("응답 모양이 다름") : err));
        }
    }

    std::optional<int> streak, today;
    std::optional<float> idle;
    if (!(fixed_.streak && fixed_.idleH && fixed_.today)) {
        // 잔디 1년치 → 연속 작업 일수, 마지막 활동 뒤 지난 시간, 오늘 contribution
        static const char* kQuery =
            "query($from: DateTime!, $to: DateTime!) { viewer { contributionsCollection(from: $from, to: $to) "
            "{ contributionCalendar { weeks { contributionDays { date contributionCount } } } } } }";
        err.clear();
        const auto d = client_.Graphql(kQuery, {{"from", IsoUtc(now - 365 * 86400.0)}, {"to", IsoUtc(now)}}, err);
        const json::Value* weeks =
            d ? Path(&*d, {"data", "viewer", "contributionsCollection", "contributionCalendar", "weeks"}) : nullptr;
        if (weeks && weeks->type == json::Value::Type::Array) {
            std::vector<DayCount> cal;
            for (const auto& w : weeks->arr) {
                const json::Value* days = w.Get("contributionDays");
                if (!days || days->type != json::Value::Type::Array) continue;
                for (const auto& dd : days->arr) {
                    if (const auto day = IsoToDay(dd.Str("date"))) {
                        cal.push_back({*day, static_cast<int>(dd.Num("contributionCount", 0))});
                    }
                }
            }
            const int td = LocalToday();
            int s = 0;
            float ih = 0;
            StreakAndIdle(cal, td, now, s, ih);
            int t = 0;
            for (const auto& dc : cal) {
                if (dc.day == td) t = dc.count;
            }
            streak = s;
            idle = ih;
            today = t;
        } else {
            errs.push_back("스트릭 확인 실패: " + (err.empty() ? std::string("응답 모양이 다름") : err));
        }
    }

    std::string joined;
    for (const auto& e : errs) joined += (joined.empty() ? "" : "; ") + e;
    {
        std::lock_guard lock(mu_);
        if (contrib) state_.contrib = *contrib;
        if (langs) state_.langs = *langs;
        if (streak && !fixed_.streak) state_.streak = *streak;
        if (idle && !fixed_.idleH) state_.idleH = *idle;
        if (today && !fixed_.today) state_.today = *today;
        state_.date = DayToIso(LocalToday());
        errMain_ = joined;
        ++version_;
    }
    if (errs.empty() && !fixed_.AnyFixed()) SaveState();   // 옵션으로 띄운 값은 저장하지 않음
}

bool GithubTriggers::Baseline(RepoSeen& r, std::string& err) {
    // 처음 볼 때는 지금 상태를 기준으로만 기억 (그 뒤에 생긴 것만 사건)
    const auto commits = client_.Api("repos/" + r.name + "/commits?per_page=50", err);
    if (!IsArray(commits)) return false;
    for (const auto& c : commits->arr) r.seen.insert(c.Str("sha"));
    const auto pulls = client_.Api("repos/" + r.name + "/pulls?state=closed&sort=updated&direction=desc&per_page=10", err);
    if (!IsArray(pulls)) return false;
    for (const auto& p : pulls->arr) r.seen.insert(NumKey("pr", p, "number"));
    const auto rels = client_.Api("repos/" + r.name + "/releases?per_page=5", err);
    if (!IsArray(rels)) return false;
    for (const auto& rel : rels->arr) r.seen.insert(NumKey("rel", rel, "id"));
    return true;
}

std::vector<std::pair<std::string, int>> GithubTriggers::Changes(RepoSeen& r, std::string& err) {
    std::vector<std::pair<std::string, int>> out;
    int mine = 0;
    if (const auto commits = client_.Api("repos/" + r.name + "/commits?per_page=50", err); IsArray(commits)) {
        for (const auto& c : commits->arr) {
            const std::string sha = c.Str("sha");
            if (!r.seen.insert(sha).second) continue;
            if (LoginOf(c, "author") == login_ || LoginOf(c, "committer") == login_) ++mine;
        }
    }
    if (const auto pulls = client_.Api("repos/" + r.name + "/pulls?state=closed&sort=updated&direction=desc&per_page=10", err);
        IsArray(pulls)) {
        for (const auto& p : pulls->arr) {
            if (!r.seen.insert(NumKey("pr", p, "number")).second) continue;
            const json::Value* merged = p.Get("merged_at");
            if (merged && merged->type == json::Value::Type::String) out.emplace_back("merge", 1);
        }
    }
    if (const auto rels = client_.Api("repos/" + r.name + "/releases?per_page=5", err); IsArray(rels)) {
        for (const auto& rel : rels->arr) {
            if (!r.seen.insert(NumKey("rel", rel, "id")).second) continue;
            const json::Value* draft = rel.Get("draft");
            if (!(draft && draft->type == json::Value::Type::Bool && draft->b)) out.emplace_back("release", 1);
        }
    }
    // 기본 브랜치가 아닌 곳에 푸시하면 새 커밋이 안 보이지만, 무언가 올라온 건 맞으니 하나로 침
    out.insert(out.begin(), {"commit", std::max(mine, 1)});
    return out;
}

void GithubTriggers::WatchPoll() {
    // 최근 푸시한 저장소들의 pushed_at 을 보고, 바뀐 저장소만 자세히 봄 (triggers.py RepoWatcher.poll)
    std::string err;
    std::vector<std::pair<std::string, int>> found;
    bool ok = true;
    if (login_.empty()) {
        const auto me = client_.Api("user", err);
        if (me) login_ = me->Str("login");
        ok = !login_.empty();
    }
    if (ok) {
        const auto repos = client_.Api("user/repos?sort=pushed&per_page=" + std::to_string(WATCH_REPOS), err);
        ok = IsArray(repos);
        for (size_t i = 0; ok && i < repos->arr.size() && !stop_; ++i) {
            const json::Value& repo = repos->arr[i];
            const std::string name = repo.Str("full_name"), pushed = repo.Str("pushed_at");
            auto it = std::find_if(repos_.begin(), repos_.end(), [&](const RepoSeen& r) { return r.name == name; });
            if (it == repos_.end()) {
                RepoSeen r;
                r.name = name;
                r.pushed = pushed;
                const auto created = ParseIsoUtc(repo.Str("created_at"));
                if (created && *created > static_cast<double>(startedUnix_)) {   // 실행 중에 새로 만든 저장소
                    found.emplace_back("repo", 1);
                } else if (!Baseline(r, err)) {
                    ok = false;   // 기준을 못 잡았으면 다음에 다시
                    break;
                }
                repos_.push_back(std::move(r));
                continue;
            }
            if (pushed == it->pushed) continue;
            it->pushed = pushed;
            for (auto& ev : Changes(*it, err)) found.push_back(std::move(ev));
        }
    }
    for (const auto& [kind, n] : found) Push(kind, n);
    if (!found.empty()) refreshAt_ = Seconds() + REFRESH_AFTER_EVENT_S;   // contribution 은 조금 늦게 반영됨
    std::lock_guard lock(mu_);
    const std::string e = ok ? std::string() : "사건 확인 실패: " + (err.empty() ? std::string("응답 모양이 다름") : err);
    if (e != errWatch_) {
        errWatch_ = e;
        ++version_;
    }
}

void GithubTriggers::Push(const std::string& kind, int n) {
    std::lock_guard lock(mu_);
    events_.push_back({++seq_, kind, n});
    if (events_.size() > KEEP_EVENTS) events_.erase(events_.begin());
    if (!fixed_.idleH) state_.idleH = 0;   // 방금 활동했으니 다시 뜨거워짐
    ++version_;
}

void GithubTriggers::SaveState() {
    // Python 판(triggers.py _save_state)과 같은 모양. 한 번에 바꿔 끼워서 읽는 쪽이 쓰다 만 파일을 보지 않게
    const std::wstring path = StateFilePath();
    if (path.empty()) return;
    std::string js;
    {
        std::lock_guard lock(mu_);
        char buf[256];
        js = "{\"langs\": {";
        for (size_t i = 0; i < state_.langs.size(); ++i) {
            std::snprintf(buf, sizeof(buf), "%s%s: %.17g", i ? ", " : "", JsonStr(state_.langs[i].first).c_str(),
                          static_cast<double>(state_.langs[i].second));
            js += buf;
        }
        std::snprintf(buf, sizeof(buf),
                      "}, \"contrib\": %d, \"streak\": %d, \"idle_h\": %.6f, \"today\": %d, \"date\": \"%s\", "
                      "\"saved_at\": %.3f}",
                      state_.contrib, state_.streak, static_cast<double>(state_.idleH), state_.today,
                      DayToIso(LocalToday()).c_str(), UnixNow());
        js += buf;
    }
    CreateDirectoryW(path.substr(0, path.rfind(L'\\')).c_str(), nullptr);
    const std::wstring tmp = path + L".cpp.tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    const BOOL ok = WriteFile(f, js.data(), static_cast<DWORD>(js.size()), &w, nullptr);
    CloseHandle(f);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(tmp.c_str());
}

// ---------------- 확인용 ----------------
GithubState GithubTriggers::CheckOnce() {
    MainCheck();
    std::lock_guard lock(mu_);
    GithubState s = state_;
    s.error = ErrorText();
    return s;
}

std::vector<GithubEvent> GithubTriggers::SelfTestWatch(int forget) {
    WatchPoll();   // 기준 잡기
    if (repos_.empty()) return {};
    RepoSeen& r = repos_.front();   // 가장 최근에 푸시한 저장소
    std::string err;
    if (const auto commits = client_.Api("repos/" + r.name + "/commits?per_page=50", err); IsArray(commits)) {
        for (int i = 0; i < forget && i < static_cast<int>(commits->arr.size()); ++i) {
            r.seen.erase(commits->arr[i].Str("sha"));
        }
    }
    r.pushed.clear();   // 푸시가 있었던 것처럼
    WatchPoll();
    Log(L"사건 감시 시험: %S 의 최근 커밋 %d개를 못 본 것으로 되돌림 (로그인 %S)", r.name.c_str(), forget, login_.c_str());
    return TakeEvents();
}

}  // namespace bh
