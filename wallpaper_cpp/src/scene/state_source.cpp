#include "scene/state_source.h"

#include <algorithm>
#include <cmath>

#include "common/json.h"
#include "github/github_calc.h"

namespace bh {

namespace {

std::optional<GithubState> FromValue(const std::optional<json::Value>& v) {
    if (!v || v->type != json::Value::Type::Object) return std::nullopt;
    GithubState s;
    if (const json::Value* langs = v->Get("langs"); langs && langs->type == json::Value::Type::Object) {
        for (const auto& [name, w] : langs->obj) {
            if (w.type == json::Value::Type::Number && std::isfinite(w.num) && w.num > 0) {
                s.langs.emplace_back(name, static_cast<float>(w.num));
            }
        }
    }
    // 손으로 고친 파일이나 깨진 응답이어도 NaN·음수가 화면 계산으로 넘어가지 않게
    const auto count = [&](const char* key) {
        const double d = v->Num(key, 0);
        return std::isfinite(d) ? static_cast<int>(std::clamp(d, 0.0, 1e6)) : 0;
    };
    s.contrib = count("contrib");
    s.streak = count("streak");
    s.today = count("today");
    if (const double b = v->Num("branches", -1); std::isfinite(b) && b >= 0) s.branches = count("branches");
    const double idle = v->Num("idle_h", 0);
    s.idleH = std::isfinite(idle) ? static_cast<float>(std::clamp(idle, 0.0, 1e6)) : 0.0f;
    s.error = v->Str("error");
    s.date = v->Str("date");
    s.savedAt = v->Num("saved_at", 0);
    if (const json::Value* cal = v->Get("calendar"); cal && cal->type == json::Value::Type::Array) {
        if (const auto start = IsoToDay(v->Str("calendar_start"))) {
            s.calendarStart = *start;
            for (const auto& c : cal->arr) {
                const double d = c.type == json::Value::Type::Number ? c.num : 0;
                s.calendar.push_back(std::isfinite(d) ? static_cast<int>(std::clamp(d, 0.0, 1e6)) : 0);
                if (s.calendar.size() >= 400) break;
            }
        }
    }
    if (const json::Value* rp = v->Get("repos"); rp && rp->type == json::Value::Type::Array) {
        for (const auto& r : rp->arr) {
            const double n = r.Num("n", 0);
            RepoActivity a{r.Str("name"), r.Str("lang"), std::isfinite(n) ? static_cast<int>(std::clamp(n, 0.0, 1e6)) : 0};
            if (!a.name.empty() && a.n > 0 && s.repos.size() < kMaxRepos) s.repos.push_back(std::move(a));
        }
    }
    if (const json::Value* ev = v->Get("events"); ev && ev->type == json::Value::Type::Array) {
        for (const auto& e : ev->arr) {
            GithubEvent g;
            g.seq = static_cast<long long>(e.Num("seq", 0));
            g.kind = e.Str("kind");
            g.n = static_cast<int>(e.Num("n", 1));
            s.events.push_back(std::move(g));
        }
    }
    return s;
}

}  // namespace

std::optional<GithubState> StateFromJson(const std::string& text) { return FromValue(json::Parse(text)); }

#ifdef _WIN32
std::optional<GithubState> ReadStateFile(const std::wstring& path) { return FromValue(json::ParseFile(path)); }
#endif

}  // namespace bh
