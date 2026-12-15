#include "github_values.h"

#include <curl/curl.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <memory>
#include <regex>
#include <set>

#include "common/json.h"
#include "github/contrib_languages.h"
#include "github/github_calc.h"
#include "physics/constants.h"
#include "gnome.h"
#include "scene/palette.h"
#include "scene/state_source.h"

namespace bh::lnx {
namespace {

using phys::CONTRIB_DAYS;
using phys::LANG_FALLBACK_DAYS;

// 어떤 값을 이번에 새로 받았는지 (못 받은 값은 지난번 값으로 채움)
struct Got {
    bool contrib = false, langs = false, calendar = false;
};

// 셸을 거치지 않고 프로그램을 돌려 표준 출력을 받음 (실패하면 nullopt)
std::optional<std::string> Run(const std::vector<std::string>& args) {
    std::string cmd;
    for (const auto& a : args) {
        std::string q = "'";
        for (char c : a) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
        cmd += q + "' ";
    }
    cmd += "2>/dev/null";
    std::unique_ptr<FILE, int (*)(FILE*)> p(popen(cmd.c_str(), "r"), pclose);
    if (!p) return std::nullopt;
    std::string out;
    std::array<char, 4096> buf{};
    for (size_t n; (n = std::fread(buf.data(), 1, buf.size(), p.get())) > 0;) out.append(buf.data(), n);
    const int rc = pclose(p.release());
    if (rc != 0) return std::nullopt;
    return out;
}

std::optional<json::Value> GhJson(const std::vector<std::string>& args) {
    std::vector<std::string> full{"gh", "api"};
    full.insert(full.end(), args.begin(), args.end());
    const auto out = Run(full);
    if (!out) return std::nullopt;
    return json::Parse(*out);
}

const json::Value* Path(const json::Value* v, std::initializer_list<const char*> keys) {
    for (const char* k : keys) {
        if (!v) return nullptr;
        v = v->Get(k);
    }
    return v;
}

bool GhReady() { return Run({"gh", "auth", "status"}).has_value(); }

std::string RepoOwner() {
    const auto url = Run({"git", "-C", BH_REPO_DIR, "remote", "get-url", "origin"});
    if (!url) return {};
    std::smatch m;
    static const std::regex re(R"(github\.com[:/]([^/]+)/)");
    return std::regex_search(*url, m, re) ? m[1].str() : std::string();
}

size_t CurlWrite(char* p, size_t size, size_t n, void* user) {
    static_cast<std::string*>(user)->append(p, size * n);
    return size * n;
}

std::optional<std::string> HttpGet(const std::string& url, std::string& err) {
    CURL* c = curl_easy_init();
    if (!c) return std::nullopt;
    std::string body;
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, CurlWrite);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "github_blackhole");
    const CURLcode rc = curl_easy_perform(c);
    long code = 0;
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK) {
        err = curl_easy_strerror(rc);
        return std::nullopt;
    }
    if (code != 200) {
        err = "HTTP " + std::to_string(code);
        return std::nullopt;
    }
    return body;
}

// ---- 깃허브 질의 (login 이 비면 gh 로그인한 본인 = viewer, 비공개 포함 / 있으면 그 사용자의 공개 정보) ----
const json::Value* Collection(const std::optional<json::Value>& d, const std::string& login) {
    return d ? Path(&*d, {"data", login.empty() ? "viewer" : "user", "contributionsCollection"}) : nullptr;
}

std::optional<json::Value> QueryCollection(const std::string& fields, const std::string& login, double from, double to) {
    std::vector<std::string> args{"graphql", "-f", "query=" + ContributionsQuery(fields, !login.empty()),
                                  "-f", "from=" + IsoUtc(from), "-f", "to=" + IsoUtc(to)};
    if (!login.empty()) args.insert(args.end(), {"-f", "login=" + login});
    return GhJson(args);
}

// 최근 CONTRIB_DAYS 일 contribution 수 (잔디와 같은 기준)
std::optional<int> QueryContrib(const std::string& login, double now) {
    const auto d = QueryCollection("contributionCalendar { totalContributions }", login, now - CONTRIB_DAYS * 86400.0, now);
    const json::Value* c = Collection(d, login);
    const json::Value* t = c ? Path(c, {"contributionCalendar", "totalContributions"}) : nullptr;
    if (!t || t->type != json::Value::Type::Number) return std::nullopt;
    return static_cast<int>(t->num);
}

// 최근 CONTRIB_DAYS 일 동안 한 contribution 의 저장소 주 언어별 비중. 언어를 알 수 있는 게 없으면 30일로 봄 (그래도 없으면 빈 값)
std::optional<LangShares> QueryLangs(const std::string& login, double now) {
    LangShares shares;
    for (const int days : {CONTRIB_DAYS, LANG_FALLBACK_DAYS}) {
        const auto d = QueryCollection(kContribLanguagesFields, login, now - days * 86400.0, now);
        const json::Value* c = Collection(d, login);
        if (!c || c->type != json::Value::Type::Object) return std::nullopt;
        shares = PickShares(ContributionLanguageScores(*c));
        if (!shares.empty()) break;
    }
    return shares;
}

// 최근 1년 날짜별 contribution (오래된 날부터)
std::optional<std::vector<DayCount>> QueryCalendar(const std::string& login, double now) {
    const auto d = QueryCollection("contributionCalendar { weeks { contributionDays { date contributionCount } } }",
                                   login, now - 365 * 86400.0, now);
    const json::Value* c = Collection(d, login);
    const json::Value* weeks = c ? Path(c, {"contributionCalendar", "weeks"}) : nullptr;
    if (!weeks || weeks->type != json::Value::Type::Array) return std::nullopt;
    std::vector<DayCount> cal;
    for (const auto& w : weeks->arr) {
        const json::Value* days = w.Get("contributionDays");
        if (!days || days->type != json::Value::Type::Array) continue;
        for (const auto& dd : days->arr) {
            if (const auto day = IsoToDay(dd.Str("date"))) cal.push_back({*day, static_cast<int>(dd.Num("contributionCount", 0))});
        }
    }
    std::sort(cal.begin(), cal.end(), [](const DayCount& a, const DayCount& b) { return a.day < b.day; });
    if (cal.empty()) return std::nullopt;
    return cal;
}

Got FromGh(Values& v, const Overrides& fixed) {
    const double now = UnixNow();
    GithubState& s = v.state;
    Got got;
    if (!fixed.contrib) {
        if (const auto c = QueryContrib({}, now)) {
            s.contrib = *c;
            got.contrib = true;
        } else {
            std::fprintf(stderr, "contribution 확인 실패\n");
        }
    }
    if (!fixed.lang) {
        if (const auto l = QueryLangs({}, now)) {
            s.langs = *l;
            got.langs = true;
        } else {
            std::fprintf(stderr, "언어 확인 실패\n");
        }
    }
    if (!(fixed.streak && fixed.idleH && fixed.today)) {
        if (const auto cal = QueryCalendar({}, now)) {
            const int td = LocalToday();
            StreakAndIdle(*cal, td, now, s.streak, s.idleH);
            for (const auto& dc : *cal) {
                if (dc.day == td) s.today = dc.count;
            }
            got.calendar = true;
        } else {
            std::fprintf(stderr, "스트릭 확인 실패\n");
        }
    }
    return got;
}

Got FromStatusJson(Values& v, std::string login) {
    if (login.empty()) login = RepoOwner();
    if (login.empty()) {
        std::fprintf(stderr, "gh 가 없고 --login 도 없어서 기본값으로 그림\n");
        return {};
    }
    static const std::regex ok("^[A-Za-z0-9][A-Za-z0-9-]{0,38}$");
    if (!std::regex_match(login, ok)) {
        std::fprintf(stderr, "깃허브 아이디가 이상함: %s\n", login.c_str());
        return {};
    }
    std::string err;
    const auto body =
        HttpGet("https://raw.githubusercontent.com/" + login + "/github_blackhole/output/status.json", err);
    const auto st = body ? json::Parse(*body) : std::nullopt;
    if (!st || st->type != json::Value::Type::Object) {
        std::fprintf(stderr, "status.json 받기 실패: %s\n", err.empty() ? "모양이 다름" : err.c_str());
        return {};
    }
    GithubState& s = v.state;
    if (const json::Value* langs = st->Get("languages"); langs && langs->type == json::Value::Type::Object) {
        for (const auto& [name, w] : langs->obj) {
            if (w.type == json::Value::Type::Number) s.langs.emplace_back(name, static_cast<float>(w.num));
        }
    }
    s.contrib = static_cast<int>(st->Num("contributions_7d", 0));
    s.streak = static_cast<int>(st->Num("streak", 0));
    // 쉰 시간: Actions 가 잰 값 + 그 뒤로 지난 시간
    if (st->Get("idle_h")) {
        const auto upd = ParseIsoUtc(st->Str("updated_at"));
        s.idleH = static_cast<float>(st->Num("idle_h", 0) + (upd ? std::max(UnixNow() - *upd, 0.0) / 3600.0 : 0.0));
    }
    if (const auto day = IsoToDay(st->Str("date")); day && *day == LocalToday()) {
        s.today = static_cast<int>(st->Num("today", 0));
    }
    v.source = "status.json (" + login + ", " + st->Str("updated_at") + ")";
    Got got;
    got.contrib = st->Get("contributions_7d") != nullptr;
    got.langs = st->Get("languages") != nullptr;
    got.calendar = st->Get("idle_h") != nullptr;
    return got;
}

// 지난번에 다 받은 값 (state.json 과 같은 모양). 조회에 실패한 값은 이것으로 채움
std::string CachePath() { return DataDir() + "/values.json"; }

std::optional<GithubState> LoadCache() {
    std::ifstream f(CachePath(), std::ios::binary);
    if (!f) return std::nullopt;
    std::stringstream ss;
    ss << f.rdbuf();
    return StateFromJson(ss.str());
}

void SaveCache(const GithubState& s) {
    const std::string js = StateToJson(s, UnixNow());
    std::error_code ec;
    std::filesystem::create_directories(DataDir(), ec);
    const std::string path = CachePath(), tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!(f << js)) return;
    }
    std::filesystem::rename(tmp, path, ec);   // 한 번에 바꿔 끼움
    if (ec) std::filesystem::remove(tmp, ec);
}

// 못 받은 값을 지난 값으로 채움. 채운 게 있으면 true
bool FillFromCache(GithubState& s, const Got& got, const Overrides& fixed, const GithubState& c) {
    bool used = false;
    if (!got.contrib && !fixed.contrib) s.contrib = c.contrib, used = true;
    if (!got.langs && !fixed.lang) s.langs = c.langs, used = true;
    if (!got.calendar) {
        if (!fixed.streak) s.streak = c.streak;
        // 쉰 시간은 저장한 뒤로 지난 시간만큼 더함. 오늘 contribution 은 같은 날일 때만
        if (!fixed.idleH) s.idleH = c.idleH + (c.savedAt > 0 ? static_cast<float>(std::max(UnixNow() - c.savedAt, 0.0) / 3600.0) : 0.0f);
        const auto day = IsoToDay(c.date);
        if (!fixed.today) s.today = day && *day == LocalToday() ? c.today : 0;
        used = true;
    }
    return used;
}

}  // namespace

Values FetchValues(const std::string& login, const Overrides& fixed) {
    Values v;
    v.source = "기본값";
    const bool allFixed = fixed.lang && fixed.contrib && fixed.streak && fixed.idleH && fixed.today;
    if (!allFixed) {
        Got got;
        if (GhReady()) {
            v.source = "gh CLI";
            got = FromGh(v, fixed);
        } else {
            got = FromStatusJson(v, login);
        }
        const bool any = fixed.lang || fixed.contrib || fixed.streak || fixed.idleH || fixed.today;
        got.contrib |= fixed.contrib.has_value();   // 옵션으로 정한 값은 받을 필요가 없었음
        got.langs |= fixed.lang.has_value();
        got.calendar |= fixed.streak && fixed.idleH && fixed.today;
        if (got.contrib && got.langs && got.calendar) {
            if (!any) SaveCache(v.state);   // 옵션으로 정한 값은 저장하지 않음
        } else if (const auto c = LoadCache(); c && FillFromCache(v.state, got, fixed, *c)) {
            v.source += " + 지난 값";
            std::fprintf(stderr, "받지 못한 값은 지난번 값으로 씀 (%s)\n", CachePath().c_str());
        }
    }
    GithubState& s = v.state;
    if (fixed.lang) s.langs = ParseLangs(*fixed.lang);
    if (fixed.contrib) s.contrib = *fixed.contrib;
    if (fixed.streak) s.streak = *fixed.streak;
    if (fixed.idleH) s.idleH = *fixed.idleH;
    if (fixed.today) s.today = *fixed.today;
    return v;
}

bool FetchProfileValues(const std::string& login, const ProfileFixed& fixed, ProfileValues& out, std::string& err) {
    static const std::regex ok("^[A-Za-z0-9][A-Za-z0-9-]{0,38}$");
    if (!login.empty() && !std::regex_match(login, ok)) {
        err = "깃허브 아이디가 이상함: " + login;
        return false;
    }
    const double now = UnixNow();
    if (fixed.lang) {
        out.langs = ParseLangs(*fixed.lang);
    } else if (const auto l = QueryLangs(login, now)) {
        out.langs = *l;
    } else {
        err = "언어 확인 실패";
        return false;
    }
    if (fixed.contrib) {   // 직접 정한 값으로 미리 보기: 잔디는 조회하지 않음 (가짜 잔디)
        out.contrib = *fixed.contrib;
        return true;
    }
    const auto c = QueryContrib(login, now);
    if (!c) {
        err = "contribution 확인 실패";
        return false;
    }
    out.contrib = *c;
    const auto cal = QueryCalendar(login, now);
    if (!cal) {
        err = "잔디 확인 실패";
        return false;
    }
    out.calendar = *cal;
    // 오늘 = 잔디의 마지막 날 (깃허브가 정한 날짜. Actions 는 UTC)
    StreakAndIdle(out.calendar, out.calendar.back().day, now, out.streak, out.idleH);
    return true;
}

}  // namespace bh::lnx
