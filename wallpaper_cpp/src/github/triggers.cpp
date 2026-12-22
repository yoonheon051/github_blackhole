#include "github/triggers.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>
#include <utility>

#include "common/log.h"
#include "github/contrib_languages.h"
#include "github/github_calc.h"
#include "physics/constants.h"

namespace bh {
namespace {

using phys::CONTRIB_DAYS;
using phys::GITHUB_POLL_S;
using phys::LANG_FALLBACK_DAYS;
// 사건 감시 (C++ 판에만 있음)
constexpr double WATCH_POLL_S = 60;
constexpr int WATCH_REPOS = 10;
constexpr double REFRESH_AFTER_EVENT_S = 45;
constexpr size_t KEEP_EVENTS = 50;

double Seconds() { return static_cast<double>(GetTickCount64()) / 1000.0; }

std::wstring StateFilePath() {
    wchar_t buf[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    return std::wstring(buf) + L"\\github_blackhole\\state.json";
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
    // 가짜 사건: 커밋 몇 개 → 머지 → 커밋 → 릴리스 를 계속 반복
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
    std::optional<std::vector<RepoActivity>> repos;
    if (!fixed_.langs) {
        // 최근 7일 동안 내가 한 contribution(커밋·이슈·PR·리뷰)의 저장소 주 언어별 비중 (크기와 같은 기간·기준)
        // 그 기간에 언어를 알 수 있는 contribution 이 없으면 30일로 보고, 그래도 없으면 원래 색을 그대로 둠
        for (const int days : {CONTRIB_DAYS, LANG_FALLBACK_DAYS}) {
            err.clear();
            const auto d = client_.Graphql(kContribLanguagesQuery,
                                           {{"from", IsoUtc(now - days * 86400.0)}, {"to", IsoUtc(now)}}, err);
            const json::Value* c = d ? Path(&*d, {"data", "viewer", "contributionsCollection"}) : nullptr;
            if (!c || c->type != json::Value::Type::Object) {
                errs.push_back("언어 확인 실패: " + (err.empty() ? std::string("응답 모양이 다름") : err));
                break;
            }
            if (days == CONTRIB_DAYS) repos = ContributionRepoScores(*c);   // S별은 크기와 같은 7일만
            LangShares shares = PickShares(ContributionLanguageScores(*c));
            if (!shares.empty()) {
                langs = std::move(shares);
                break;
            }
        }
    }

    std::optional<int> streak, today;
    std::optional<float> idle;
    std::vector<int> calendar;
    int calStart = 0;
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
            // 은하수 띠: 깃허브 잔디처럼 53주 전 일요일부터 오늘까지 (질의는 1년까지라 맨 앞 며칠은 0일 수 있음)
            const int start = td - ((td + 4) % 7) - 52 * 7;   // 1970-01-01 은 목요일 → (day+4)%7 = 0 이 일요일
            calendar.assign(static_cast<size_t>(td - start + 1), 0);
            for (const auto& dc : cal) {
                if (dc.day >= start && dc.day <= td) calendar[static_cast<size_t>(dc.day - start)] = dc.count;
            }
            calStart = start;
        } else {
            errs.push_back("스트릭 확인 실패: " + (err.empty() ? std::string("응답 모양이 다름") : err));
        }
    }

    err.clear();
    CheckBranches(err);   // 저장하는 값에 들어가게. 실패는 1분마다 하는 확인이 알림

    std::string joined;
    for (const auto& e : errs) joined += (joined.empty() ? "" : "; ") + e;
    {
        std::lock_guard lock(mu_);
        if (contrib) state_.contrib = *contrib;
        if (langs) state_.langs = *langs;
        if (repos) state_.repos = std::move(*repos);
        if (streak && !fixed_.streak) state_.streak = *streak;
        if (idle && !fixed_.idleH) {
            // 달력은 contribution 반영이 늦으니, 방금 본 사건이 더 최근이면 그 시각을 씀
            float h = *idle;
            if (lastEventUnix_ > 0) h = std::min(h, static_cast<float>(std::max(now - lastEventUnix_, 0.0) / 3600.0));
            state_.idleH = h;
        }
        if (today && !fixed_.today) state_.today = *today;
        if (!calendar.empty()) {
            state_.calendarStart = calStart;
            state_.calendar = std::move(calendar);
            if (fixed_.today) state_.calendar.back() = *fixed_.today;
        }
        state_.date = DayToIso(LocalToday());
        errMain_ = joined;
        ++version_;
    }
    if (errs.empty() && !fixed_.AnyFixed()) SaveState();   // 옵션으로 띄운 값은 저장하지 않음
}

bool GithubTriggers::CheckBranches(std::string& err) {
    // 포크·보관한 저장소는 빼고, 저장소마다 기본 브랜치 하나와 자동으로 만들어지는 브랜치(output, gh-pages)를 뺀 수
    static const char* kQuery =
        "query { viewer { repositories(first: 100, ownerAffiliations: OWNER, isFork: false, "
        "orderBy: {field: PUSHED_AT, direction: DESC}) { nodes { isArchived defaultBranchRef { name } "
        "refs(refPrefix: \"refs/heads/\") { totalCount } "
        "output: ref(qualifiedName: \"refs/heads/output\") { name } "
        "pages: ref(qualifiedName: \"refs/heads/gh-pages\") { name } } } } }";
    const auto d = client_.Graphql(kQuery, {}, err);
    const json::Value* nodes = d ? Path(&*d, {"data", "viewer", "repositories", "nodes"}) : nullptr;
    if (!nodes || nodes->type != json::Value::Type::Array) return false;
    int total = 0;
    for (const auto& r : nodes->arr) {
        const json::Value* archived = r.Get("isArchived");
        if (archived && archived->type == json::Value::Type::Bool && archived->b) continue;
        const json::Value* def = r.Get("defaultBranchRef");
        const json::Value* refs = r.Get("refs");
        if (!def || def->type != json::Value::Type::Object || !refs) continue;   // 빈 저장소
        int n = static_cast<int>(refs->Num("totalCount", 0)) - 1;
        for (const char* key : {"output", "pages"}) {
            const json::Value* b = r.Get(key);
            if (b && b->type == json::Value::Type::Object && b->Str("name") != def->Str("name")) --n;
        }
        total += std::max(n, 0);
    }
    std::lock_guard lock(mu_);
    if (total != state_.branches) {
        state_.branches = total;
        ++version_;
    }
    return true;
}

bool GithubTriggers::Baseline(RepoSeen& r, std::string& err) {
    // 처음 볼 때는 지금 상태를 기준으로만 기억 (그 뒤에 생긴 것만 사건)
    const auto commits = client_.Api("repos/" + r.name + "/commits?per_page=50", err);
    if (IsArray(commits)) {
        for (const auto& c : commits->arr) r.seen.insert(c.Str("sha"));
    } else if (err.find("HTTP 409") != std::string::npos) {
        err.clear();   // 커밋이 하나도 없는 빈 저장소: 빈 기준으로 시작
    } else {
        return false;
    }
    const auto pulls = client_.Api("repos/" + r.name + "/pulls?state=closed&sort=updated&direction=desc&per_page=10", err);
    if (!IsArray(pulls)) return false;
    for (const auto& p : pulls->arr) r.seen.insert(NumKey("pr", p, "number"));
    const auto rels = client_.Api("repos/" + r.name + "/releases?per_page=5", err);
    if (!IsArray(rels)) return false;
    for (const auto& rel : rels->arr) r.seen.insert(NumKey("rel", rel, "id"));
    return true;
}

bool GithubTriggers::PushedSince(const std::string& repo, const std::string& since, std::string& err) {
    // pushed_at 은 브랜치를 지우거나 Actions 봇이 푸시해도 바뀌므로, 저장소 활동 목록에서 내가 올린 것만 가려냄
    const auto acts = client_.Api("repos/" + repo + "/activity?per_page=100", err);
    if (!IsArray(acts)) return false;
    const double from = ParseIsoUtc(since).value_or(static_cast<double>(startedUnix_));
    for (const auto& a : acts->arr) {
        const std::string type = a.Str("activity_type");
        if (type != "push" && type != "force_push" && type != "branch_creation") continue;
        const auto at = ParseIsoUtc(a.Str("timestamp"));
        if (at && *at > from && LoginOf(a, "actor") == login_) return true;
    }
    return false;
}

std::vector<std::pair<std::string, int>> GithubTriggers::Changes(RepoSeen& r, const std::string& since,
                                                                 std::string& err) {
    std::vector<std::pair<std::string, int>> out;
    int mine = 0, fresh = 0;
    if (const auto commits = client_.Api("repos/" + r.name + "/commits?per_page=50", err); IsArray(commits)) {
        for (const auto& c : commits->arr) {
            const std::string sha = c.Str("sha");
            if (!r.seen.insert(sha).second) continue;
            ++fresh;
            if (LoginOf(c, "author") == login_ || LoginOf(c, "committer") == login_) ++mine;
        }
    }
    if (const auto pulls = client_.Api("repos/" + r.name + "/pulls?state=closed&sort=updated&direction=desc&per_page=10", err);
        IsArray(pulls)) {
        for (const auto& p : pulls->arr) {
            if (!r.seen.insert(NumKey("pr", p, "number")).second) continue;
            // 브랜치를 지우면 옛 PR 도 '방금 수정됨'으로 올라오므로, 켠 뒤에 머지된 것만
            const auto merged = ParseIsoUtc(p.Str("merged_at"));
            if (merged && *merged > static_cast<double>(startedUnix_)) out.emplace_back("merge", 1);
        }
    }
    if (const auto rels = client_.Api("repos/" + r.name + "/releases?per_page=5", err); IsArray(rels)) {
        for (const auto& rel : rels->arr) {
            if (!r.seen.insert(NumKey("rel", rel, "id")).second) continue;
            const json::Value* draft = rel.Get("draft");
            if (!(draft && draft->type == json::Value::Type::Bool && draft->b)) out.emplace_back("release", 1);
        }
    }
    // 기본 브랜치가 아닌 곳에 푸시하면 새 커밋이 안 보이지만, 내가 푸시한 게 맞으면 하나로 침.
    // 새 커밋이 보이는데 전부 남의 것(공동작업자)이면 내 사건이 아님
    if (mine > 0) {
        out.insert(out.begin(), {"commit", mine});
    } else if (fresh == 0 && PushedSince(r.name, since, err)) {
        out.insert(out.begin(), {"commit", 1});
    }
    return out;
}

void GithubTriggers::WatchPoll() {
    // 최근 푸시한 저장소들의 pushed_at 을 보고, 바뀐 저장소만 자세히 봄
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
                    ok = false;   // 기준을 못 잡은 저장소만 다음에 다시 (나머지는 계속 봄)
                    continue;
                }
                repos_.push_back(std::move(r));
                continue;
            }
            if (pushed == it->pushed) continue;
            const std::string since = std::exchange(it->pushed, pushed);
            for (auto& ev : Changes(*it, since, err)) found.push_back(std::move(ev));
        }
    }
    if (ok && !stop_) ok = CheckBranches(err);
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
    lastEventUnix_ = UnixNow();
    ++version_;
}

void GithubTriggers::SaveState() {
    // 한 번에 바꿔 끼워서 읽는 쪽이 쓰다 만 파일을 보지 않게
    const std::wstring path = StateFilePath();
    if (path.empty()) return;
    std::string js;
    {
        std::lock_guard lock(mu_);
        js = StateToJson(state_, UnixNow());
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
