#include "scene/state_source.h"

#include <algorithm>

#include "common/json.h"

namespace bh {

std::optional<GithubState> ReadStateFile(const std::wstring& path) {
    const auto v = json::ParseFile(path);
    if (!v || v->type != json::Value::Type::Object) return std::nullopt;
    GithubState s;
    if (const json::Value* langs = v->Get("langs"); langs && langs->type == json::Value::Type::Object) {
        for (const auto& [name, w] : langs->obj) {
            if (w.type == json::Value::Type::Number) s.langs.emplace_back(name, static_cast<float>(w.num));
        }
    }
    s.contrib = static_cast<int>(v->Num("contrib", 0));
    s.streak = static_cast<int>(v->Num("streak", 0));
    s.idleH = static_cast<float>(v->Num("idle_h", 0));
    s.today = static_cast<int>(v->Num("today", 0));
    s.error = v->Str("error");
    s.date = v->Str("date");
    s.savedAt = v->Num("saved_at", 0);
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

}  // namespace bh
