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
#include "gnome.h"
#include "scene/palette.h"
#include "scene/state_source.h"

namespace bh::lnx {
namespace {

// triggers.py 설정값
constexpr int CONTRIB_DAYS = 7;
constexpr int LANG_FALLBACK_DAYS = 30;
constexpr size_t MIX_TOP = 3;
constexpr double MIX_MIN_SHARE = 0.12;
constexpr float COOL_FULL_H = 24 * 7;

double UnixNow() { return static_cast<double>(std::time(nullptr)); }

// 어떤 값을 이번에 새로 받았는지 (못 받은 값은 지난번 값으로 채움)
struct Got {
    bool contrib = false, langs = false, calendar = false;
};

std::string IsoUtc(double unixSec) {
    const std::time_t t = static_cast<std::time_t>(unixSec);
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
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

Got FromGh(Values& v, const Overrides& fixed) {
    const double now = UnixNow();
    GithubState& s = v.state;
    Got got;
    if (!fixed.contrib) {
        static const char* q =
            "query($from: DateTime!, $to: DateTime!) { viewer { contributionsCollection(from: $from, to: $to) "
            "{ contributionCalendar { totalContributions } } } }";
        const auto d = GhJson({"graphql", "-f", std::string("query=") + q, "-f", "from=" + IsoUtc(now - CONTRIB_DAYS * 86400.0),
                               "-f", "to=" + IsoUtc(now)});
        const json::Value* t = d ? Path(&*d, {"data", "viewer", "contributionsCollection", "contributionCalendar",
                                              "totalContributions"})
                                 : nullptr;
        if (t && t->type == json::Value::Type::Number) {
            s.contrib = static_cast<int>(t->num);
            got.contrib = true;
        } else {
            std::fprintf(stderr, "contribution 확인 실패\n");
        }
    }
    if (!fixed.lang) {
        // 최근 7일 동안 내가 한 contribution 의 저장소 주 언어별 비중. 언어를 알 수 있는 게 없으면 30일로 봄
        for (const int days : {CONTRIB_DAYS, LANG_FALLBACK_DAYS}) {
            const auto d = GhJson({"graphql", "-f", std::string("query=") + kContribLanguagesQuery, "-f",
                                   "from=" + IsoUtc(now - days * 86400.0), "-f", "to=" + IsoUtc(now)});
            const json::Value* c = d ? Path(&*d, {"data", "viewer", "contributionsCollection"}) : nullptr;
            if (!c || c->type != json::Value::Type::Object) {
                std::fprintf(stderr, "언어 확인 실패\n");
                break;
            }
            s.langs = PickShares(ContributionLanguageScores(*c));
            got.langs = true;   // 받기는 했음 (비어 있으면 30일로 한 번 더)
            if (!s.langs.empty()) break;
        }
    }
    if (!(fixed.streak && fixed.idleH && fixed.today)) {
        static const char* q =
            "query($from: DateTime!, $to: DateTime!) { viewer { contributionsCollection(from: $from, to: $to) "
            "{ contributionCalendar { weeks { contributionDays { date contributionCount } } } } } }";
        const auto d = GhJson({"graphql", "-f", std::string("query=") + q, "-f", "from=" + IsoUtc(now - 365 * 86400.0),
                               "-f", "to=" + IsoUtc(now)});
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
            StreakAndIdle(cal, td, now, s.streak, s.idleH);
            for (const auto& dc : cal) {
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
    // 쉰 시간: Actions 가 잰 값 + 그 뒤로 지난 시간 (Android 판과 같음)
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

std::string JsonStr(const std::string& t) {
    std::string o = "\"";
    for (unsigned char c : t) {
        if (c == '"' || c == '\\') o += '\\', o += static_cast<char>(c);
        else if (c < 0x20) {
            char b[8];
            std::snprintf(b, sizeof(b), "\\u%04x", c);
            o += b;
        } else o += static_cast<char>(c);
    }
    return o + "\"";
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
    char buf[256];
    std::string js = "{\"langs\": {";
    for (size_t i = 0; i < s.langs.size(); ++i) {
        std::snprintf(buf, sizeof(buf), "%s%s: %.17g", i ? ", " : "", JsonStr(s.langs[i].first).c_str(),
                      static_cast<double>(s.langs[i].second));
        js += buf;
    }
    int y;
    unsigned m, d;
    CivilFromDays(LocalToday(), y, m, d);
    std::snprintf(buf, sizeof(buf),
                  "}, \"contrib\": %d, \"streak\": %d, \"idle_h\": %.6f, \"today\": %d, \"date\": \"%04d-%02u-%02u\", "
                  "\"saved_at\": %.3f}",
                  s.contrib, s.streak, static_cast<double>(s.idleH), s.today, y, m, d, UnixNow());
    js += buf;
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
    if (known.size() > MIX_TOP) known.resize(MIX_TOP);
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
    int y;
    unsigned m, d;
    CivilFromDays(last + 1, y, m, d);   // 마지막 활동한 날이 끝난 때(그다음 날 0시, 로컬 시각)부터
    std::tm tm{};
    tm.tm_year = y - 1900;
    tm.tm_mon = static_cast<int>(m) - 1;
    tm.tm_mday = static_cast<int>(d);
    tm.tm_isdst = -1;
    idleH = static_cast<float>(std::max((nowUnix - static_cast<double>(std::mktime(&tm))) / 3600.0, 0.0));
}

int DaysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<int>(doe) - 719468;
}

std::optional<int> IsoToDay(const std::string& s) {
    int y = 0, m = 0, d = 0;
    if (std::sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31) return std::nullopt;
    return DaysFromCivil(y, static_cast<unsigned>(m), static_cast<unsigned>(d));
}

std::optional<double> ParseIsoUtc(const std::string& s) {
    std::tm tm{};
    if (std::sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min,
                    &tm.tm_sec) != 6) {
        return std::nullopt;
    }
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    const std::time_t t = timegm(&tm);
    if (t == -1) return std::nullopt;
    return static_cast<double>(t);
}

int LocalToday() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    return DaysFromCivil(tm.tm_year + 1900, static_cast<unsigned>(tm.tm_mon + 1), static_cast<unsigned>(tm.tm_mday));
}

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

}  // namespace bh::lnx
