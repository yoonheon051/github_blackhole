#include "common/json.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <cstdlib>

namespace bh::json {
namespace {

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}

    bool ParseValue(Value& v, int depth = 0) {
        if (depth > 64) return false;   // 너무 깊으면 거부 (스택 보호)
        SkipWs();
        if (i_ >= s_.size()) return false;
        const char c = s_[i_];
        if (c == '{') return ParseObject(v, depth);
        if (c == '[') return ParseArray(v, depth);
        if (c == '"') {
            v.type = Value::Type::String;
            return ParseString(v.str);
        }
        if (Match("true")) { v.type = Value::Type::Bool; v.b = true; return true; }
        if (Match("false")) { v.type = Value::Type::Bool; v.b = false; return true; }
        if (Match("null")) { v.type = Value::Type::Null; return true; }
        if (Match("NaN")) { v.type = Value::Type::Number; v.num = 0; return true; }   // Python json 이 쓸 수 있음
        char* end = nullptr;
        v.num = std::strtod(s_.c_str() + i_, &end);
        if (end == s_.c_str() + i_) return false;
        v.type = Value::Type::Number;
        i_ = static_cast<size_t>(end - s_.c_str());
        return true;
    }
    bool AtEnd() {
        SkipWs();
        return i_ == s_.size();
    }

private:
    void SkipWs() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
    }
    bool Match(const char* word) {
        size_t n = std::char_traits<char>::length(word);
        if (s_.compare(i_, n, word) != 0) return false;
        i_ += n;
        return true;
    }
    static void AppendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    bool ParseHex4(unsigned& cp) {
        if (i_ + 4 > s_.size()) return false;
        cp = static_cast<unsigned>(std::strtoul(s_.substr(i_, 4).c_str(), nullptr, 16));
        i_ += 4;
        return true;
    }
    bool ParseString(std::string& out) {
        ++i_;   // 여는 따옴표
        while (i_ < s_.size()) {
            const char c = s_[i_++];
            if (c == '"') return true;
            if (c != '\\') {
                out += c;
                continue;
            }
            if (i_ >= s_.size()) return false;
            const char e = s_[i_++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    unsigned cp = 0;
                    if (!ParseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp < 0xDC00 && Match("\\u")) {   // 서로게이트 쌍
                        unsigned lo = 0;
                        if (!ParseHex4(lo)) return false;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    AppendUtf8(out, cp);
                    break;
                }
                default: out += e; break;
            }
        }
        return false;
    }
    bool ParseArray(Value& v, int depth) {
        v.type = Value::Type::Array;
        ++i_;
        SkipWs();
        if (i_ < s_.size() && s_[i_] == ']') { ++i_; return true; }
        for (;;) {
            Value item;
            if (!ParseValue(item, depth + 1)) return false;
            v.arr.push_back(std::move(item));
            SkipWs();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == ',') { ++i_; continue; }
            if (s_[i_] == ']') { ++i_; return true; }
            return false;
        }
    }
    bool ParseObject(Value& v, int depth) {
        v.type = Value::Type::Object;
        ++i_;
        SkipWs();
        if (i_ < s_.size() && s_[i_] == '}') { ++i_; return true; }
        for (;;) {
            SkipWs();
            if (i_ >= s_.size() || s_[i_] != '"') return false;
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (i_ >= s_.size() || s_[i_] != ':') return false;
            ++i_;
            Value item;
            if (!ParseValue(item, depth + 1)) return false;
            v.obj[key] = std::move(item);
            SkipWs();
            if (i_ >= s_.size()) return false;
            if (s_[i_] == ',') { ++i_; continue; }
            if (s_[i_] == '}') { ++i_; return true; }
            return false;
        }
    }

    const std::string& s_;
    size_t i_ = 0;
};

}  // namespace

std::optional<Value> Parse(const std::string& text) {
    Parser p(text);
    Value v;
    if (!p.ParseValue(v) || !p.AtEnd()) return std::nullopt;
    return v;
}

#ifdef _WIN32
std::optional<Value> ParseFile(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return std::nullopt;
    LARGE_INTEGER size{};
    std::string text;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (4 << 20)) {
        text.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        if (!ReadFile(f, text.data(), static_cast<DWORD>(text.size()), &got, nullptr)) got = 0;
        text.resize(got);
    }
    CloseHandle(f);
    if (text.empty()) return std::nullopt;
    return Parse(text);
}
#endif

}  // namespace bh::json
