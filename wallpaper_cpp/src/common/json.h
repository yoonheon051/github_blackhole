#pragma once
// 아주 작은 JSON 읽기 (state.json·깃허브 응답 정도만 읽으면 돼서 외부 라이브러리 없이)
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bh::json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object } type = Type::Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Value> arr;
    std::map<std::string, Value> obj;

    const Value* Get(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        auto it = obj.find(key);
        return it == obj.end() ? nullptr : &it->second;
    }
    double Num(const std::string& key, double fallback) const {
        const Value* v = Get(key);
        return v && v->type == Type::Number ? v->num : fallback;
    }
    std::string Str(const std::string& key) const {
        const Value* v = Get(key);
        return v && v->type == Type::String ? v->str : std::string();
    }
};

// 실패하면 빈 값
std::optional<Value> Parse(const std::string& text);
#ifdef _WIN32
std::optional<Value> ParseFile(const std::wstring& path);
#endif

}  // namespace bh::json
