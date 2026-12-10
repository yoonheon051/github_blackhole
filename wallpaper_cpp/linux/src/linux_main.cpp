// 블랙홀 배경화면 - 리눅스(GNOME) C++ 판 (blackhole_linux.py 를 옮긴 것, 같은 옵션·같은 파일)
//
// GNOME 은 바탕화면 아이콘 뒤에 창을 붙일 수 없어서, 화면 크기 그림·영상을 만들어 배경화면으로 지정함.
//   blackhole_linux                   한 장 그려서 GNOME 배경화면으로 (그릴 때마다 원반이 조금씩 돈 모습)
//   blackhole_linux --loop            15분마다 다시
//   blackhole_linux --video [--loop]  이음매 없이 반복되는 영상(WebM/VP9, GStreamer)을 Hanabi 확장에 지정
//                                     (값이 바뀔 때만 다시 만듦)
//   blackhole_linux --restore         원래 배경화면으로
//   blackhole_linux --out a.png|a.webm  파일만 만들고 지정하지 않음 (확인용)
//   테스트: --lang Python:3,Kotlin:2 --contrib 40 --streak 14 --idle 120 --size 2560x1440
//
// 그리기는 Android 판과 같은 GLES 렌더러(src/gles)를 EGL 로 화면 없이 돌림 → GPU 가 있으면 GPU,
// 없으면 Mesa llvmpipe(CPU). Python·numpy 가 필요 없음. GPU 없이 4코어에서 1920x1080 12초 영상이 약 22초
// (그리기 18초 + 인코딩. Python 판은 그리기만 약 26초)
#include <sys/wait.h>

#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "egl_offscreen.h"
#include "github_values.h"
#include "gles/gles_renderer.h"
#include "gles/live_scene.h"
#include "gnome.h"
#include "image_io.h"
#include "physics/constants.h"
#include "scene/hole_controller.h"

using namespace bh;
namespace fs = std::filesystem;

namespace {

constexpr int kPollS = 15 * 60;   // triggers.py GITHUB_POLL_S
constexpr int kStreakFull = 14;   // triggers.py STREAK_FULL (영상 다시 만들지 정할 때만 씀)

struct Options {
    bool loop = false, video = false, restore = false;
    std::string login, out;
    int w = 0, h = 0;
    int fps = 30;
    double seconds = 12.0;
    int bitrate = 8000;   // kbps
    lnx::Overrides fixed;
};

double Now() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

std::string Stamp() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

bool EndsWith(const std::string& s, const char* suf) {
    const std::string x(suf);
    return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}

// 그림판 하나 (화면 크기). 한 번 구우면 원반 각도만 바꿔 여러 장 그릴 수 있음
class Scene {
public:
    bool Init(int w, int h, const GithubState& s, std::string& err) {
        w_ = w;
        h_ = h;
        if (!egl_.Init(w, h, err)) return false;
        const HoleTargets t = TargetsFromState(s);
        HoleController ctrl(t);
        scale_ = t.scale;
        kerr_ = SpinToKerr(t.spin);
        heat_ = t.heat;
        LiveConfig cfg;
        cfg.canvasW = w;
        cfg.canvasH = h;   // sizeOfWidth 0 → 블랙홀 = 화면 높이 × 0.8 (Windows·Python 판과 같음)
        const HoleLayout hole = LiveScene::Layout(cfg);
        const phys::HoleGeometry g = phys::BakeGeometry(hole.size, scale_, kerr_);
        if (!r_.Init(w, h, hole, {ctrl.palette(), ctrl.dim(), scale_, kerr_}, g)) {
            err = r_.error();
            return false;
        }
        r_.SetTint(ctrl.tint());
        return true;
    }
    std::vector<uint32_t> Frame(double t) {
        r_.Draw(t * phys::SPIN_SPEED);
        return r_.ReadPixelsBgra();
    }
    // 이음매 없는 반복: 지금 모습과 한 바퀴 전 모습을 섞어서 마지막 프레임이 첫 프레임으로 이어지게
    // (tools/make_profile.py·blackhole_linux.py 와 같은 방법)
    void LoopFrame(double t, double T, std::vector<uint32_t>& out) {
        const std::vector<uint32_t> a = Frame(t + T), b = Frame(t);
        const int k = static_cast<int>(std::lround(t / T * 256));
        out.resize(a.size());
        for (size_t i = 0; i < a.size(); ++i) {
            uint32_t px = 0xFF000000u;
            for (int sh = 0; sh < 24; sh += 8) {
                const int ca = (a[i] >> sh) & 255, cb = (b[i] >> sh) & 255;
                px |= static_cast<uint32_t>(((256 - k) * ca + k * cb + 128) >> 8) << sh;
            }
            out[i] = px;
        }
    }
    int w() const { return w_; }
    int h() const { return h_; }
    std::string Describe() const {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "크기 %.2f, 자전 %.3f, 열기 %.2f, %s", scale_, kerr_, heat_, egl_.Renderer().c_str());
        return buf;
    }
    float scale() const { return scale_; }
    float heat() const { return heat_; }

private:
    EglOffscreen egl_;
    GlesRenderer r_;
    int w_ = 0, h_ = 0;
    float scale_ = 1, kerr_ = 0, heat_ = 1;
};

bool MakeVideo(Scene& scene, const Options& o, const std::string& path, std::string& err) {
    const int n = std::max(2, static_cast<int>(std::lround(o.fps * o.seconds)));
    const std::string tmp = path + ".part";
    if (const fs::path dir = fs::path(path).parent_path(); !dir.empty()) {
        std::error_code ec;
        fs::create_directories(dir, ec);   // 없는 폴더면 gst 가 쓰지 못함
    }
    const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    std::string q = "'";
    for (char c : tmp) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    q += "'";
    char head[512];
    std::snprintf(head, sizeof(head),
                  "gst-launch-1.0 -q fdsrc fd=0 ! rawvideoparse width=%d height=%d format=bgra framerate=%d/1 ! "
                  "videoconvert ! video/x-raw,format=I420 ! vp9enc deadline=1 cpu-used=6 end-usage=vbr "
                  "target-bitrate=%d row-mt=true threads=%u keyframe-max-dist=%d ! webmmux ! filesink location=",
                  scene.w(), scene.h(), o.fps, o.bitrate * 1000, threads, o.fps * 2);
    const std::string cmd = head + q;   // 경로가 길어도 잘리지 않게
    // gst 가 없거나 먼저 끝나면 쓰기가 실패함. SIGPIPE 는 main 에서 무시하므로 프로세스가 죽지 않고 여기로 옴
    FILE* p = popen(cmd.c_str(), "w");
    if (!p) {
        err = "gst-launch-1.0 을 실행하지 못함 (sudo apt install gstreamer1.0-tools gstreamer1.0-plugins-good)";
        return false;
    }
    std::vector<uint32_t> frame;
    bool ok = true;
    for (int i = 0; i < n && ok; ++i) {
        scene.LoopFrame(i * o.seconds / n, o.seconds, frame);
        ok = std::fwrite(frame.data(), 4, frame.size(), p) == frame.size();
    }
    const int rc = pclose(p);
    if (rc != 0 || !ok) {
        std::error_code ec;
        fs::remove(tmp, ec);
        err = WIFEXITED(rc) && WEXITSTATUS(rc) == 127
                  ? "gst-launch-1.0 이 없음 (sudo apt install gstreamer1.0-tools gstreamer1.0-plugins-good)"
                  : "gst-launch 인코딩 실패 (gstreamer1.0-plugins-good 의 vp9enc 가 있나요?)";
        return false;
    }
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) {
        err = "영상 파일을 옮기지 못함: " + ec.message();
        return false;
    }
    return true;
}

std::string Summary(const lnx::Values& v) {
    const GithubState& s = v.state;
    char buf[256];
    std::snprintf(buf, sizeof(buf), "[%s]  언어: %s  7일 contribution: %d  스트릭: %d일  쉰 시간: %.0fh",
                  v.source.c_str(), s.langs.empty() ? "기본색" : DescribeLangs(s.langs).c_str(), s.contrib, s.streak,
                  s.idleH);
    return buf;
}

// 한 번: 값 받기 → 그리기 → 지정. lastKey: --video 에서 값이 그대로면 다시 만들지 않으려고
bool Once(const Options& o, std::string& lastKey) {
    auto [w, h] = o.w ? std::pair<int, int>{o.w, o.h} : lnx::ScreenSize();
    const lnx::Values v = lnx::FetchValues(o.login, o.fixed);
    const auto t0 = std::chrono::steady_clock::now();

    if (o.video) {
        const HoleTargets t = TargetsFromState(v.state);
        char key[512];
        std::snprintf(key, sizeof(key), "%dx%d|%s|%.3f|%d|%.2f", w, h, DescribeLangs(v.state.langs).c_str(), t.scale,
                      std::min(v.state.streak, kStreakFull), t.heat);
        if (lastKey == key) return true;
        lastKey = key;
    }

    Scene scene;
    std::string err;
    if (!scene.Init(w, h, v.state, err)) {
        std::fprintf(stderr, "그리기 준비 실패: %s\n", err.c_str());
        lastKey.clear();   // 다음에 같은 값이어도 다시 시도
        return false;
    }
    std::error_code ec;
    fs::create_directories(lnx::DataDir(), ec);
    const std::string stamp = std::to_string(static_cast<long long>(Now()));

    if (o.video) {
        const std::string path = !o.out.empty() ? o.out : lnx::DataDir() + "/loop-" + stamp + ".webm";
        if (!MakeVideo(scene, o, path, err)) {
            std::fprintf(stderr, "%s\n", err.c_str());
            lastKey.clear();
            return false;
        }
        if (o.out.empty()) {
            if (!lnx::HanabiSetVideo(path, err)) {
                std::fprintf(stderr, "%s\n", err.c_str());
                lastKey.clear();
                return false;
            }
            // 개요 화면·일시정지 때 보이는 정지 배경도 같은 모습으로
            lnx::BackupOriginal();
            const std::string png = lnx::DataDir() + "/wallpaper-" + stamp + ".png";
            if (WritePng(png, w, h, scene.Frame(0.0)) && lnx::SetWallpaper(png)) lnx::RemoveOld("wallpaper-", png);
            lnx::RemoveOld("loop-", path);
        }
        std::printf("%s  %s  (%s)  영상 %dx%d %.0f초 → %s\n", Stamp().c_str(), Summary(v).c_str(),
                    scene.Describe().c_str(), w, h,
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), path.c_str());
        std::fflush(stdout);
        return true;
    }

    const double t = std::fmod(Now() / 60.0, 1000.0);   // 그릴 때마다 원반이 조금씩 돌아간 모습
    const std::string path = !o.out.empty() ? o.out : lnx::DataDir() + "/wallpaper-" + stamp + ".png";
    const std::vector<uint32_t> px = scene.Frame(t);
    const bool ok = EndsWith(path, ".bmp") ? WriteBmp(path, w, h, px) : WritePng(path, w, h, px);
    if (!ok) {
        std::fprintf(stderr, "저장 실패: %s\n", path.c_str());
        return false;
    }
    if (o.out.empty()) {
        lnx::BackupOriginal();
        if (!lnx::SetWallpaper(path)) {   // 파일 이름을 매번 바꿔야 GNOME 이 새 그림을 다시 읽음
            std::fprintf(stderr, "gsettings 로 배경화면을 지정하지 못함\n");
            return false;
        }
        lnx::RemoveOld("wallpaper-", path);
    }
    std::printf("%s  %s  (%s)  %dx%d %.1f초 → %s\n", Stamp().c_str(), Summary(v).c_str(), scene.Describe().c_str(), w,
                h, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), path.c_str());
    std::fflush(stdout);
    return true;
}

int Usage() {
    std::fprintf(stderr,
                 "사용법: blackhole_linux [--loop] [--video] [--restore] [--login 아이디] [--size WxH] [--out 파일]\n"
                 "                        [--lang Python:3,Kotlin:1] [--contrib N] [--streak N] [--idle 시간] [--today N]\n"
                 "                        [--fps 30] [--seconds 12] [--bitrate 8000]\n");
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);   // 영상 인코더(gst)가 먼저 끝나도 죽지 않고 실패로 처리
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "%s 뒤에 값이 필요함\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--loop") o.loop = true;
        else if (a == "--video") o.video = true;
        else if (a == "--restore") o.restore = true;
        else if (a == "--login") o.login = next();
        else if (a == "--out") o.out = next();
        else if (a == "--size") {
            const std::string s = next();
            if (std::sscanf(s.c_str(), "%dx%d", &o.w, &o.h) != 2 || o.w < 16 || o.h < 16) return Usage();
        } else if (a == "--lang") o.fixed.lang = next();
        else if (a == "--contrib") o.fixed.contrib = std::atoi(next().c_str());
        else if (a == "--streak") o.fixed.streak = std::atoi(next().c_str());
        else if (a == "--idle") o.fixed.idleH = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--today") o.fixed.today = std::atoi(next().c_str());
        else if (a == "--fps") o.fps = std::clamp(std::atoi(next().c_str()), 1, 60);
        else if (a == "--seconds") o.seconds = std::clamp(std::atof(next().c_str()), 1.0, 120.0);
        else if (a == "--bitrate") o.bitrate = std::max(100, std::atoi(next().c_str()));
        else return Usage();
    }
    if (o.restore) return lnx::RestoreOriginal() ? 0 : 1;
    if (o.video && !o.out.empty() && !EndsWith(o.out, ".webm")) {
        std::fprintf(stderr, "--video 의 --out 은 .webm 이어야 함\n");
        return 2;
    }

    std::string lastKey;
    for (;;) {
        const bool ok = Once(o, lastKey);
        if (!o.loop) return ok ? 0 : 1;
        std::this_thread::sleep_for(std::chrono::seconds(kPollS));
    }
}
