#include "gnome.h"

#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <regex>
#include <sstream>
#include <vector>

#include "common/json.h"

namespace fs = std::filesystem;

namespace bh::lnx {
namespace {

constexpr const char* kBgSchema = "org.gnome.desktop.background";
constexpr const char* kBgKeys[] = {"picture-uri", "picture-uri-dark", "picture-options"};
constexpr const char* kHanabiUuid = "hanabi-extension@jeffshee.github.io";
constexpr const char* kHanabiSchema = "io.github.jeffshee.hanabi-extension";

std::string Home() {
    const char* h = std::getenv("HOME");
    return h ? h : ".";
}

// 셸 없이 실행 (fork/exec). out 이 있으면 표준 출력을 받음
int Exec(const std::vector<std::string>& args, std::string* out = nullptr) {
    int pipefd[2] = {-1, -1};
    if (out && pipe(pipefd) != 0) return -1;
    const pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        if (out) {
            dup2(pipefd[1], STDOUT_FILENO);
            close(pipefd[0]);
            close(pipefd[1]);
        }
        std::vector<char*> argv;
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        _exit(127);
    }
    if (out) {
        close(pipefd[1]);
        std::array<char, 4096> buf{};
        for (ssize_t n; (n = read(pipefd[0], buf.data(), buf.size())) > 0;) out->append(buf.data(), static_cast<size_t>(n));
        close(pipefd[0]);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

std::string GsGet(const std::string& key) {
    std::string out;
    Exec({"gsettings", "get", kBgSchema, key}, &out);
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out;
}

bool GsSet(const std::string& key, const std::string& value) {
    return Exec({"gsettings", "set", kBgSchema, key, value}) == 0;
}

std::string JsonEscape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        o += c;
    }
    return o;
}

std::string BackupPath() { return DataDir() + "/original_wallpaper.json"; }

}  // namespace

std::string DataDir() {
    const char* x = std::getenv("XDG_DATA_HOME");
    return (x && *x ? std::string(x) : Home() + "/.local/share") + "/github_blackhole";
}

std::pair<int, int> ScreenSize() {
    std::string out;
    std::pair<int, int> best{0, 0};
    if (Exec({"xrandr", "--current"}, &out) == 0) {   // Wayland 에서도 XWayland 로 해상도가 보임
        static const std::regex re(R"((\d+)x(\d+)\s+[\d.]+\*)");
        for (std::sregex_iterator it(out.begin(), out.end(), re), end; it != end; ++it) {
            const int w = std::stoi((*it)[1]), h = std::stoi((*it)[2]);
            if (w * h > best.first * best.second) best = {w, h};
        }
    }
    return best.first ? best : std::pair<int, int>{1920, 1080};
}

void BackupOriginal() {
    if (fs::exists(BackupPath())) return;
    std::string body = "{";
    bool first = true;
    for (const char* k : kBgKeys) {
        const std::string v = GsGet(k);
        if (std::string(k) == "picture-uri" && v.find(DataDir()) != std::string::npos) return;   // 이미 블랙홀
        body += (first ? "" : ", ") + std::string("\"") + k + "\": \"" + JsonEscape(v) + "\"";
        first = false;
    }
    body += "}";
    std::error_code ec;
    fs::create_directories(DataDir(), ec);
    std::ofstream(BackupPath()) << body;
}

bool RestoreOriginal() {
    std::ifstream in(BackupPath());
    if (!in) {
        std::printf("저장된 원래 배경화면이 없음\n");
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    const auto v = json::Parse(ss.str());
    if (!v || v->type != json::Value::Type::Object) return false;
    for (const auto& [k, val] : v->obj) {
        if (val.type == json::Value::Type::String && !val.str.empty()) GsSet(k, val.str);
    }
    std::error_code ec;
    fs::remove(BackupPath(), ec);
    std::printf("원래 배경화면으로 되돌림\n");
    return true;
}

bool SetWallpaper(const std::string& pngPath) {
    const std::string uri = "'file://" + pngPath + "'";
    return GsSet("picture-options", "'zoom'") && GsSet("picture-uri", uri) && GsSet("picture-uri-dark", uri);
}

bool HanabiSetVideo(const std::string& path, std::string& err) {
    const std::string dir = Home() + "/.local/share/gnome-shell/extensions/" + kHanabiUuid + "/schemas";
    if (!fs::is_directory(dir)) {
        err = "Hanabi 확장이 설치돼 있지 않음 (" + dir + ")";
        return false;
    }
    if (Exec({"gsettings", "--schemadir", dir, "set", kHanabiSchema, "video-path", "'" + path + "'"}) != 0) {
        err = "gsettings 실패";
        return false;
    }
    return true;
}

void RemoveOld(const std::string& prefix, const std::string& keep) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(DataDir(), ec)) {
        const std::string name = e.path().filename().string();
        if (name.rfind(prefix, 0) == 0 && e.path().string() != keep) fs::remove(e.path(), ec);
    }
}

}  // namespace bh::lnx
