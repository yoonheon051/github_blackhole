// 블랙홀 움직이는 배경화면 (C++ / Direct3D 11)
// 깃허브 상태는 github/triggers.* 가 낮은 우선순위 워커 스레드에서 확인하고, 여기서 부드럽게 반영
//
// 실행 옵션
//   --window          바탕화면 대신 보통 창에 그림 (개발·확인용, 창을 닫으면 끝)
//   --lang 언어:비중   색 지정 (예: Python:3,Kotlin:1). 없으면 지난번에 저장한 state.json
//   --contrib N       최근 7일 contribution 수 (크기). 없으면 state.json
//   --fps N           기본 품질의 초당 프레임 (기본 30)
//   --force-warp      GPU 대신 WARP(CPU)로 그림 (GPU 없는 PC 흉내)
//   --blit            flip 대신 blit 스왑체인 (flip 이 안 보이는 환경용)
//   --no-layered      바탕화면 자식 창을 layered 로 만들지 않음 (24H2 이전 Windows 확인용)
//   --seconds N       N 초 뒤 스스로 끝냄 (부하 측정용)
//   --streak N / --idle H   연속 작업 일수 / 마지막 활동 뒤 시간 (없으면 state.json)
//   --today N         오늘 contribution
//   --demo            깃허브 사건 대신 몇 초마다 가짜 사건 (확인용)
//   --offline         깃허브를 확인하지 않음 (state.json·옵션 값으로 고정, 자동 업데이트도 안 함)
//   --no-update       새 exe 가 릴리스에 올라와도 바꾸지 않음 (자동 업데이트는 설치된 exe 일 때만 함)
//   --check-update    릴리스의 새 exe 를 한 번 확인하고 끝 (설치된 exe 면 바꿈, 아니면 받아서 확인만)
//   --check-github [watch]   깃허브 확인을 한 번 하고 기록에 남긴 뒤 끝 (watch: 사건 감시 시험도)
//   --snapshot a.bmp [--size 864] [--t 1.3] [--black]   블랙홀 하나를 BMP 로 저장하고 끝 (확인용)
//       [--fx commit:3,merge:1] [--today N]   0초에 사건을 일으키고 t 초 뒤 효과까지 그림
//   --snapshot a.bmp --desktop 1920x1080 [--taskbar 48] [--t 2] [--fx merge:1] [--fake-calendar]
//       바탕화면 전체(배경 + 블랙홀 + 작업표시줄 위 은하수 띠)를 BMP 로 (띠 확인용. 달력이 없으면 가짜 잔디)
//       [--frames N [--frame-fps 15]]   t 초부터 N 장을 a_000.bmp, a_001.bmp … 로 (띠 반짝임 같은 움직임 확인용)
//       [--monitors 2 | --monitors 1920,2560]   바탕화면을 가로로 모니터 N 개(같은 너비) 또는 적은 너비들로 나눠 그림 (여러 모니터 확인용)
//   --no-band         은하수 띠를 그리지 않음
//   --flat-band       은하수 띠를 비스듬한 은하수 대신 작업표시줄 위 얇은 띠로
//   --no-einstein     비스듬한 은하수를 블랙홀 바로 뒤로 옮기지 않고, 렌즈도 블랙홀 둘레에만 (아인슈타인 고리 없음)
// 끄기: Ctrl+Alt+Q
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <ctime>
#include <fstream>
#include <future>
#include <thread>
#include <memory>
#include <string>
#include <vector>

#include "common/log.h"
#include "gfx/gpu.h"
#include "gfx/renderer.h"
#include "physics/blackhole_model.h"
#include "physics/constants.h"
#include "platform/desktop_host.h"
#include "platform/power.h"
#include "platform/updater.h"
#include "platform/wallpaper_window.h"
#include "github/triggers.h"
#include "scene/effects.h"
#include "scene/galaxy_band.h"
#include "scene/hole_controller.h"
#include "scene/palette.h"
#include "scene/quality.h"
#include "scene/state_source.h"

namespace bh {
namespace {

constexpr float kSizeRatio = 0.8f;   // 모니터 높이 대비 블랙홀 그림 크기
constexpr int kHotkeyId = 1;
constexpr int kCrashLimit = 5;       // 10분 안에 이만큼 실패하면 포기 (계속 죽으면서 CPU 쓰지 않게)

struct Options {
    bool window = false;
    bool forceWarp = false;
    bool blit = false;
    bool layered = true;
    int fps = 30;
    double seconds = 0;
    std::string lang;
    int contrib = -1;
    int streak = -1;
    double idle = -1;
    int today = -1;
    bool demo = false;
    bool github = true;      // --offline 이면 false
    bool update = true;      // --no-update 이면 false
    bool checkUpdate = false;   // --check-update
    int checkGithub = 0;     // --check-github (1), --check-github watch (2)
    std::wstring snapPath;   // --snapshot
    int snapSize = 864;
    double snapT = 1.3;
    int snapFrames = 1;          // --frames
    double frameFps = 15;        // --frame-fps
    bool snapBlack = false;
    std::string snapFx;          // --fx kind:n,...
    int deskW = 0, deskH = 0;    // --desktop WxH (바탕화면 전체 스냅숏)
    int taskbar = 48;            // --taskbar
    std::vector<int> monitorW;   // --monitors (바탕화면 스냅숏을 가로로 나눈 모니터 너비들, 비면 하나)
    int monitorN = 1;
    bool fakeCalendar = false;   // --fake-calendar
    bool band = true;            // --no-band 이면 false
    bool diagonal = true;        // --flat-band 이면 false (작업표시줄 위 얇은 띠)
    bool einstein = true;        // --no-einstein 이면 false
    // 비스듬한 은하수가 블랙홀 바로 뒤를 지나고 렌즈를 화면 전체에 (아인슈타인 고리)
    bool FullLens() const { return band && diagonal && einstein; }
};

std::string Narrow(const wchar_t* w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring Widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}

Options ParseOptions() {
    Options o;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        auto next = [&]() -> const wchar_t* { return i + 1 < argc ? argv[++i] : L""; };
        if (a == L"--window") o.window = true;
        else if (a == L"--force-warp") o.forceWarp = true;
        else if (a == L"--blit") o.blit = true;
        else if (a == L"--no-layered") o.layered = false;
        else if (a == L"--fps") o.fps = std::max(1, _wtoi(next()));
        else if (a == L"--seconds") o.seconds = _wtof(next());
        else if (a == L"--lang") o.lang = Narrow(next());
        else if (a == L"--contrib") o.contrib = _wtoi(next());
        else if (a == L"--streak") o.streak = _wtoi(next());
        else if (a == L"--idle") o.idle = _wtof(next());
        else if (a == L"--today") o.today = _wtoi(next());
        else if (a == L"--demo") o.demo = true;
        else if (a == L"--offline" || a == L"--no-bridge") o.github = false;
        else if (a == L"--no-update") o.update = false;
        else if (a == L"--check-update") o.checkUpdate = true;
        else if (a == L"--check-github") {
            o.checkGithub = 1;
            if (i + 1 < argc && std::wstring(argv[i + 1]) == L"watch") {
                o.checkGithub = 2;
                ++i;
            }
        }
        else if (a == L"--snapshot") o.snapPath = next();
        else if (a == L"--size") o.snapSize = std::max(16, _wtoi(next()) / 2 * 2);
        else if (a == L"--t") o.snapT = _wtof(next());
        else if (a == L"--frames") o.snapFrames = std::clamp(_wtoi(next()), 1, 2000);
        else if (a == L"--frame-fps") o.frameFps = std::max(1.0, _wtof(next()));
        else if (a == L"--black") o.snapBlack = true;
        else if (a == L"--fx") o.snapFx = Narrow(next());
        else if (a == L"--desktop") {
            const std::wstring v = next();
            const size_t x = v.find(L'x');
            if (x != std::wstring::npos) {
                o.deskW = std::max(64, _wtoi(v.substr(0, x).c_str()));
                o.deskH = std::max(64, _wtoi(v.substr(x + 1).c_str()));
            }
        }
        else if (a == L"--taskbar") o.taskbar = std::max(0, _wtoi(next()));
        else if (a == L"--monitors") {
            const std::wstring v = next();
            if (v.find(L',') == std::wstring::npos) {
                o.monitorN = std::clamp(_wtoi(v.c_str()), 1, 4);
            } else {
                for (size_t pos = 0; pos <= v.size() && o.monitorW.size() < 4;) {
                    size_t end = v.find(L',', pos);
                    if (end == std::wstring::npos) end = v.size();
                    o.monitorW.push_back(std::max(64, _wtoi(v.substr(pos, end - pos).c_str())));
                    pos = end + 1;
                }
            }
        }
        else if (a == L"--fake-calendar") o.fakeCalendar = true;
        else if (a == L"--no-band") o.band = false;
        else if (a == L"--flat-band") o.diagonal = false;
        else if (a == L"--no-einstein") o.einstein = false;
    }
    LocalFree(argv);
    return o;
}

class Clock {
public:
    Clock() {
        QueryPerformanceFrequency(&freq_);
        QueryPerformanceCounter(&start_);
    }
    double Now() const {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return static_cast<double>(t.QuadPart - start_.QuadPart) / freq_.QuadPart;
    }

private:
    LARGE_INTEGER freq_{}, start_{};
};

// 프로세스가 쓴 CPU 시간 (초)
double ProcessCpuSeconds() {
    FILETIME c, e, k, u;
    GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
    auto sec = [](const FILETIME& f) {
        return ((static_cast<unsigned long long>(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7;
    };
    return sec(k) + sec(u);
}

// CPU 사용량을 '한 코어 기준 %'로 주기적으로 기록
class CpuMeter {
public:
    void Start(double now) {
        lastWall_ = now;
        lastCpu_ = ProcessCpuSeconds();
    }
    void Tick(double now, const wchar_t* label, bool force = false) {
        if (!force && now - lastWall_ < 60) return;
        const double cpu = ProcessCpuSeconds();
        const double wall = now - lastWall_;
        if (wall > 0.5) Log(L"%s CPU %.1f%% (한 코어 기준, %.0f초 평균)", label, (cpu - lastCpu_) / wall * 100, wall);
        lastWall_ = now;
        lastCpu_ = cpu;
    }

private:
    double lastWall_ = 0, lastCpu_ = 0;
};

struct Scene {
    SceneParams params;
    float spin = 1;   // 회전 속도 배율 (스트릭)
};

// 모니터 하나 (그림판 좌표) → 가운데 블랙홀. 렌즈·주변 빛은 이 모니터 안만
HoleLayout HoleOnMonitor(const RECT& m) {
    const int mh = m.bottom - m.top;
    HoleLayout h{(m.left + m.right) / 2, m.top + mh / 2, static_cast<int>(mh * kSizeRatio) / 2 * 2};
    h.areaL = m.left;
    h.areaT = m.top;
    h.areaR = m.right;
    h.areaB = m.bottom;
    return h;
}

void ClipToMonitor(BandLayout& b, const RECT& m) {
    b.clipL = m.left;
    b.clipT = m.top;
    b.clipR = m.right;
    b.clipB = m.bottom;
}

// 확인용 스냅숏: 블랙홀 하나(또는 --desktop 이면 바탕화면 전체)를 화면 없이 그려서 BMP 로 저장
int RunSnapshot(const Options& opt, const Scene& scene, GithubState state) {
    Gpu gpu;
    const bool desk = opt.deskW > 0;
    const UINT n = static_cast<UINT>(opt.snapSize);
    const UINT sw = desk ? static_cast<UINT>(opt.deskW) : n, sh = desk ? static_cast<UINT>(opt.deskH) : n;
    if (!gpu.InitOffscreen(sw, sh, opt.forceWarp)) return 1;
    Renderer r;
    std::vector<HoleLayout> holes{{opt.snapSize / 2, opt.snapSize / 2, opt.snapSize}};
    std::vector<BandLayout> bands;
    if (desk) {
        // 가로로 같은 크기 모니터 N 개 (실제 바탕화면처럼 모니터마다 블랙홀·띠 하나, 띠는 자기 모니터 안만)
        holes.clear();
        std::vector<int> widths = opt.monitorW;
        if (widths.empty()) widths.assign(opt.monitorN, opt.deskW / opt.monitorN);
        int left = 0;
        for (const int mw : widths) {
            const RECT area{left, 0, std::min(left + mw, opt.deskW), opt.deskH};
            left += mw;
            if (area.right <= area.left) break;
            holes.push_back(HoleOnMonitor(area));
            if (!opt.band) continue;
            bands.push_back(MakeBandLayout(area.left, area.right - area.left, opt.deskH, opt.deskH - opt.taskbar, opt.diagonal));
            if (widths.size() > 1) ClipToMonitor(bands.back(), area);
            if (opt.FullLens()) BandThrough(bands.back(), holes.back().cx - 0.5f, holes.back().cy - 0.5f, holes.back().size);
        }
        if (state.calendar.empty() || opt.fakeCalendar) {
            const int td = LocalToday(), start = td - ((td + 4) % 7) - 52 * 7;
            state.calendarStart = start;
            state.calendar = DemoCalendar(td - start + 1, 7);
            Log(L"스냅숏: 가짜 잔디로 그림");
        }
    }
    SceneParams params = scene.params;
    params.fullLens = desk && opt.FullLens();   // 블랙홀 하나 스냅숏은 렌즈를 정사각형 안만
    if (!r.Init(gpu, holes, params, opt.snapBlack, bands)) return 1;
    const BandLook look = MakeBandLook(state, opt.diagonal);
    r.SetBandLook(look);
    BandEffects bfx;   // 띠의 움직이는 빛: 0초에 사건 → t 초 모습 (평소 반짝임·오늘 별 숨쉬기 포함)
    std::vector<BandFrame> frames;
    std::vector<std::vector<FxSplat>> per(bands.size());
    auto buildBand = [&](double t) {
        bfx.Activity(t);
        for (size_t k = 0; k < bands.size(); ++k) bfx.Build(t, frames[k], scene.params.palette, per[k]);
        r.SetBandEffects(per, true);
    };
    if (!bands.empty()) {
        bfx.SetAmbient(true);
        for (const auto& b : bands) frames.push_back(MakeBandFrame(b, look));
        size_t pos = 0;
        while (pos < opt.snapFx.size()) {
            size_t end = opt.snapFx.find(',', pos);
            if (end == std::string::npos) end = opt.snapFx.size();
            const std::string item = opt.snapFx.substr(pos, end - pos);
            const size_t colon = item.find(':');
            bfx.Trigger(item.substr(0, colon), colon == std::string::npos ? 1 : std::atoi(item.c_str() + colon + 1), 0.0);
            pos = end + 1;
        }
        buildBand(opt.snapT);
        Log(L"스냅숏 띠: %dx%d (y %d), 띠 %zu개, 빛 점 %zu개", bands[0].w, bands[0].h, bands[0].y, bands.size(), per[0].size());
    }
    HoleEffects fx;
    Rgb fxTint = PaletteAverage(scene.params.palette);
    for (float& c : fxTint) c *= scene.params.dim;
    fx.SetSStars(SStarsFromRepos(state.repos));   // 저장소마다 블랙홀 둘레를 도는 S별
    fx.SetBelt(state.branches);                  // 남은 작업 브랜치마다 돌 하나
    const bool holeFx = !opt.snapFx.empty() || opt.today > 0 || fx.Active();
    if (holeFx) {
        // 0초에 사건 → t 초까지 30fps 로 진행한 효과
        fx.SetAmbient(std::max(opt.today, 0), 0.0);
        size_t pos = 0;
        while (pos < opt.snapFx.size()) {
            size_t end = opt.snapFx.find(',', pos);
            if (end == std::string::npos) end = opt.snapFx.size();
            const std::string item = opt.snapFx.substr(pos, end - pos);
            const size_t colon = item.find(':');
            const int count = colon == std::string::npos ? 1 : std::atoi(item.c_str() + colon + 1);
            fx.Trigger(item.substr(0, colon), count, 0.0);
            pos = end + 1;
        }
        Rgb glow{};
        std::vector<FxSplat> splats;
        for (int k = 0; k / 30.0 <= opt.snapT + 1e-6; ++k) fx.Build(k / 30.0, scene.params.scale, fxTint, splats, glow);
        r.SetEffects(splats, glow);
        Log(L"스냅숏 효과: 빛 점 %zu개, 플레어 빛 %.3f", splats.size(), glow[0]);
    }
    auto save = [&](const std::wstring& path) {
        std::vector<uint32_t> px;
        if (!gpu.Readback(px)) return false;
        BITMAPFILEHEADER fh{};
    BITMAPINFOHEADER ih{sizeof(ih)};
        ih.biWidth = static_cast<LONG>(sw);
        ih.biHeight = -static_cast<LONG>(sh);   // 위에서 아래
        ih.biPlanes = 1;
        ih.biBitCount = 32;
        fh.bfType = 0x4D42;
        fh.bfOffBits = sizeof(fh) + sizeof(ih);
        fh.bfSize = fh.bfOffBits + static_cast<DWORD>(px.size() * 4);
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) return false;
        DWORD w = 0;
        WriteFile(f, &fh, sizeof(fh), &w, nullptr);
        WriteFile(f, &ih, sizeof(ih), &w, nullptr);
        WriteFile(f, px.data(), static_cast<DWORD>(px.size() * 4), &w, nullptr);
        CloseHandle(f);
        return true;
    };
    if (opt.snapFrames <= 1) {
        r.Draw(opt.snapT * phys::SPIN_SPEED, std::vector<bool>(holes.size(), true));
        if (!save(opt.snapPath)) return 1;
        Log(L"스냅숏 저장: %s", opt.snapPath.c_str());
        return 0;
    }
    // 여러 장: 두 번째부터는 실제 배경화면처럼 바뀐 곳(블랙홀 정사각형·띠 빛 점 자리)만 다시 그림 → 지우기도 같이 확인됨
    const size_t dot = opt.snapPath.find_last_of(L'.');
    const std::wstring stem = opt.snapPath.substr(0, dot), ext = dot == std::wstring::npos ? L".bmp" : opt.snapPath.substr(dot);
    for (int i = 0; i < opt.snapFrames; ++i) {
        const double t = opt.snapT + i / opt.frameFps;
        if (i > 0 && !bands.empty()) buildBand(t);
        if (i > 0 && holeFx) {
            Rgb glow{};
            std::vector<FxSplat> splats;
            fx.Build(t, scene.params.scale, fxTint, splats, glow);
            r.SetEffects(splats, glow);
        }
        r.Draw(t * phys::SPIN_SPEED, std::vector<bool>(holes.size(), true));
        wchar_t num[16];
        std::swprintf(num, 16, L"_%03d", i);
        if (!save(stem + num + ext)) return 1;
    }
    Log(L"스냅숏 %d장 저장: %s_000%s …", opt.snapFrames, stem.c_str(), ext.c_str());

    return 0;
}

bool g_relaunch = false;   // 새 exe 로 바꿔 끼워서, 끝낼 때 다시 켬

// 메시지를 모두 처리. Ctrl+Alt+Q 나 WM_QUIT, 업데이트를 마쳤으면 false
bool PumpMessages() {
    MSG msg;
    bool keep = true;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT || (msg.message == WM_HOTKEY && msg.wParam == kHotkeyId)) keep = false;
        if (msg.message == WM_BH_UPDATED) {
            g_relaunch = true;
            keep = false;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return keep;
}

// seconds 동안 (또는 메시지가 올 때까지) 잠듦. CPU 를 쓰지 않고 기다림
void SleepUntil(HANDLE timer, double seconds) {
    if (seconds <= 0) return;
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(seconds * 1e7);   // 100ns 단위, 음수 = 지금부터
    SetWaitableTimerEx(timer, &due, 0, nullptr, nullptr, nullptr, 0);
    MsgWaitForMultipleObjectsEx(1, &timer, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
}

enum class End { Quit, Restart, Fail };

// ---------------- 깃허브 상태 ----------------
// 옵션으로 지정한 값은 고정
void ApplyOverrides(const Options& opt, GithubState& s) {
    if (!opt.lang.empty()) s.langs = ParseLangs(opt.lang);
    if (opt.contrib >= 0) s.contrib = opt.contrib;
    if (opt.streak >= 0) s.streak = opt.streak;
    if (opt.idle >= 0) s.idleH = static_cast<float>(opt.idle);
    if (opt.today >= 0) s.today = opt.today;
}

// 켤 때 첫 값: 지난번에 확인한 state.json
//   쉰 시간은 저장한 뒤 지난 만큼 늘리고, 오늘 contribution 은 저장한 날이 오늘일 때만
GithubState InitialState(const Options& opt) {
    GithubState s;
    if (const auto saved = ReadStateFile(DataDir() + L"\\state.json")) {
        s = *saved;
        if (s.idleH > 0 && s.savedAt > 0) s.idleH += static_cast<float>(std::max(UnixNow() - s.savedAt, 0.0) / 3600);
        if (s.date != DayToIso(LocalToday())) s.today = 0;
    }
    s.events.clear();
    ApplyOverrides(opt, s);
    return s;
}

std::wstring Describe(const GithubState& s) {
    wchar_t buf[512];
    std::swprintf(buf, 512, L"언어 %s, contribution %d → 크기 %.2f, 스트릭 %d일 → 회전 x%.2f·자전 %.2f, 쉰 시간 %.0f시간 → 열기 %.2f, 오늘 %d",
                  Widen(DescribeLangs(s.langs)).c_str(), s.contrib, ContribToScale(s.contrib), s.streak,
                  StreakToSpin(s.streak), SpinToKerr(StreakToSpin(s.streak)), s.idleH, IdleToHeat(s.idleH), s.today);
    return buf;
}

TriggerOverrides MakeOverrides(const Options& opt) {
    TriggerOverrides o;
    if (!opt.lang.empty()) o.langs = ParseLangs(opt.lang);
    if (opt.contrib >= 0) o.contrib = opt.contrib;
    if (opt.streak >= 0) o.streak = opt.streak;
    if (opt.idle >= 0) o.idleH = static_cast<float>(opt.idle);
    if (opt.today >= 0) o.today = opt.today;
    o.demo = opt.demo;
    return o;
}

// 세션(바탕화면 창에 붙은 동안)이 바뀌어도 이어지는 것
struct Live {
    Options opt;
    GithubState state;
    std::unique_ptr<GithubTriggers> triggers;   // --offline 이면 없음
    std::unique_ptr<HoleController> ctrl;
    float bakedScale = 1, bakedKerr = 0;   // 지금 GPU 에 올라간 그림의 크기·자전
    double lastPoll = -1;
    std::string lastError;
    std::vector<GithubEvent> pending;   // 아직 효과로 바꾸지 않은 사건
    HoleEffects fx;                     // 사건 효과 (모든 모니터의 블랙홀에 같이 그림)
    BandEffects bandFx;                 // 은하수 띠의 사건 효과 (모든 모니터의 띠에 같이)
};

// 1초마다 깃허브 트리거 값이 바뀌었는지 보고, 바뀌었으면 목표를 바꿈 (잠깐 잠그고 복사만 하니 가벼움)
void PollState(Live& lv, double now) {
    if (now - lv.lastPoll < 1.0 || !lv.triggers) return;
    lv.lastPoll = now;
    for (auto& e : lv.triggers->TakeEvents()) {
        Log(L"사건: %s x%d", Widen(e.kind).c_str(), e.n);
        lv.pending.push_back(std::move(e));
    }
    GithubState s;
    if (!lv.triggers->Poll(s)) return;
    ApplyOverrides(lv.opt, s);
    const bool changed = s.langs != lv.state.langs || s.contrib != lv.state.contrib || s.streak != lv.state.streak ||
                         std::abs(IdleToHeat(s.idleH) - IdleToHeat(lv.state.idleH)) > 1e-3f || s.today != lv.state.today;
    if (changed) Log(L"상태 바뀜: %s", Describe(s).c_str());
    if (s.error != lv.lastError) Log(L"깃허브: %s", s.error.empty() ? L"다시 잘 됨" : Widen(s.error).c_str());
    lv.lastError = s.error;
    if (s.repos != lv.state.repos) lv.fx.SetSStars(SStarsFromRepos(s.repos));
    if (s.branches != lv.state.branches) {
        Log(L"남은 작업 브랜치: %d → %d", lv.state.branches, s.branches);
        lv.fx.SetBelt(s.branches);
    }
    lv.state = std::move(s);
    lv.ctrl->SetTargets(TargetsFromState(lv.state));
}

// 워커 스레드 하나에서 낮은 우선순위로 굽기 (화면 그리기를 방해하지 않게)
std::future<std::vector<phys::HoleGeometry>> BakeInBackground(std::vector<int> sizes, float scale, float kerr,
                                                              bool fullLens) {
    std::packaged_task<std::vector<phys::HoleGeometry>()> task([sizes, scale, kerr, fullLens] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
        std::vector<phys::HoleGeometry> out;
        for (int size : sizes) out.push_back(phys::BakeGeometry(size, scale, kerr, nullptr, fullLens));
        return out;
    });
    auto fut = task.get_future();
    std::thread(std::move(task)).detach();
    return fut;
}

// 바탕화면 뒤 창 하나에 붙어서 그림. 끝난 이유를 돌려줌
End RunSession(Live& lv, HWND host, HANDLE timer, const Clock& clock, std::wstring& why) {
    const Options& opt = lv.opt;
    HoleController& ctrl = *lv.ctrl;

    // ---- 창과 블랙홀 위치 ----
    WallpaperWindow win;
    std::vector<RECT> monitors;
    std::vector<HoleLayout> holes;
    std::vector<BandLayout> bands;
    int W = 0, H = 0;
    if (opt.window) {
        W = 1280;
        H = 800;
        if (!win.CreateTopLevel(W, H)) return End::Fail;
        holes.push_back({W / 2, H / 2, static_cast<int>(H * kSizeRatio) / 2 * 2});
        bands.push_back(MakeBandLayout(0, W, H, H - 8, opt.diagonal));
        if (opt.FullLens()) BandThrough(bands.back(), holes.back().cx - 0.5f, holes.back().cy - 0.5f, holes.back().size);
    } else {
        RECT rc{};
        GetClientRect(host, &rc);
        W = rc.right - rc.left;
        H = rc.bottom - rc.top;
        const POINT origin = VirtualOrigin();   // WorkerW 는 모든 모니터를 덮으므로 가상 화면 원점 기준으로
        monitors = ListMonitors();
        const std::vector<RECT> work = ListWorkAreas();
        for (size_t i = 0; i < monitors.size(); ++i) {
            const RECT& m = monitors[i];
            const int mh = m.bottom - m.top;
            const RECT area{m.left - origin.x, m.top - origin.y, m.right - origin.x, m.bottom - origin.y};
            holes.push_back(HoleOnMonitor(area));
            // 은하수 띠: 작업표시줄 바로 위 (작업 영역을 못 읽으면 모니터 아래 끝)
            const LONG workBottom = i < work.size() ? work[i].bottom : m.bottom;
            bands.push_back(MakeBandLayout(area.left, area.right - area.left, mh, workBottom - origin.y, opt.diagonal));
            ClipToMonitor(bands.back(), area);   // 띠 끝이 옆 모니터로 넘어가지 않게 이 모니터 안만
            // 아인슈타인 고리: 띠 가운데 줄이 이 모니터의 블랙홀 중심을 지나게
            if (opt.FullLens()) BandThrough(bands.back(), holes.back().cx - 0.5f, holes.back().cy - 0.5f, holes.back().size);
        }
        if (!win.CreateChild(host, W, H, opt.layered)) return End::Fail;
    }

    // ---- GPU ----
    Gpu gpu;
    if (!gpu.Init(win.hwnd(), static_cast<UINT>(W), static_cast<UINT>(H), opt.forceWarp,
                  opt.blit ? PresentModel::Blit : PresentModel::Flip)) {
        why = L"GPU 준비 실패";
        return End::Fail;
    }
    Renderer renderer;
    const double t0 = clock.Now();
    SceneParams params{ctrl.palette(), ctrl.dim(), lv.bakedScale, lv.bakedKerr, opt.FullLens()};
    if (!opt.band) bands.clear();
    if (!renderer.Init(gpu, holes, params, false, bands)) {
        why = L"렌더러 준비 실패";
        return End::Fail;
    }
    BandLook bandLook = MakeBandLook(lv.state, opt.diagonal);
    renderer.SetBandLook(bandLook);
    std::vector<BandFrame> bandFrames;   // 잔디 별 자리·오늘 별 (잔디가 바뀔 때만 다시 구함)
    for (const auto& b : bands) bandFrames.push_back(MakeBandFrame(b, bandLook));
    double lastBandDraw = -1;
    bool bandWasActive = false;
    std::vector<std::vector<FxSplat>> bandSplats(bands.size());
    ctrl.MarkBackgroundPainted();
    Log(L"그리기 시작: %s, 화면 %dx%d, 블랙홀 %zu개, 준비 %.0fms, 스왑체인 %s%s", gpu.adapterName().c_str(), W, H,
        holes.size(), (clock.Now() - t0) * 1000, opt.blit ? L"blit" : L"flip",
        opt.window ? L" (창 모드)" : (opt.layered ? L" (layered)" : L""));

    // ---- 루프 ----
    QualityManager quality(gpu.isWarp(), opt.fps);
    PowerState power = QueryPower();
    quality.SetPower(power);
    Tier lastTier = quality.tier();
    Log(L"품질: %s%s%s", TierName(lastTier), power.onBattery ? L" (배터리)" : L"", power.batterySaver ? L" (절전)" : L"");

    std::vector<bool> visible(holes.size(), true);
    double last = clock.Now(), lastCover = -1, lastLayout = last, lastPower = last, lastBg = last;
    bool staticDrawn = false;
    std::future<std::vector<phys::HoleGeometry>> baking;
    float bakingScale = 0, bakingKerr = 0;
    double bakeStart = 0;
    CpuMeter meter;
    meter.Start(last);
    std::vector<FxSplat> fxSplats;
    const double endAt = opt.seconds > 0 ? last + opt.seconds : 0;

    for (;;) {
        const double now = clock.Now();
        if (!PumpMessages()) return End::Quit;
        if (endAt > 0 && now >= endAt) {
            meter.Tick(now, L"측정 끝:", true);
            return End::Quit;
        }
        if (!win.Alive()) {
            if (opt.window) return End::Quit;
            why = L"바탕화면 창이 사라짐 (탐색기 재시작·업데이트 등)";
            return End::Restart;
        }
        if (win.CloseRequested()) return End::Quit;

        // 2초마다: 모니터 구성·전원 상태
        if (now - lastLayout > 2.0) {
            lastLayout = now;
            if (!opt.window) {
                if (!SameRects(ListMonitors(), monitors)) {
                    why = L"모니터 구성이 바뀜";
                    return End::Restart;
                }
                RECT rc{};
                GetClientRect(host, &rc);
                if (rc.right - rc.left != W || rc.bottom - rc.top != H) {
                    why = L"바탕화면 크기가 바뀜";
                    return End::Restart;
                }
            }
        }
        if (now - lastPower > 2.0) {
            lastPower = now;
            const PowerState p = QueryPower();
            if (!(p == power)) {
                power = p;
                quality.SetPower(p);
            }
        }
        quality.Tick(now);
        const Tier tier = quality.tier();
        if (tier != lastTier) {
            Log(L"품질 바뀜: %s → %s", TierName(lastTier), TierName(tier));
            lastTier = tier;
            staticDrawn = false;
        }

        // 0.5초마다: 최대화·전체화면 창에 가려진 모니터는 그리기를 멈춤
        if (!opt.window && now - lastCover > 0.5) {
            lastCover = now;
            const std::vector<bool> covered = CoveredMonitors(monitors);
            for (size_t i = 0; i < visible.size(); ++i) {
                const bool v = !covered[i];
                if (v && !visible[i]) staticDrawn = false;   // 다시 보이면 정지 그림도 한 번 다시
                visible[i] = v;
            }
        }
        bool anyVisible = false;
        for (bool v : visible) anyVisible |= v;

        const double dt = now - last;
        last = now;
        meter.Tick(now, L"1분 평균:");

        // ---- 깃허브 상태 → 목표 → 부드럽게 ----
        PollState(lv, now);
        ctrl.Update(dt);
        if (!bands.empty()) {   // 잔디·스트릭·언어·열기(20칸)가 바뀌었을 때만 띠를 다시 그림 (많아야 15분에 한 번쯤)
            BandLook look = MakeBandLook(lv.state, opt.diagonal);
            if (!(look == bandLook)) {
                bandLook = std::move(look);
                renderer.SetBandLook(bandLook);
                for (size_t k = 0; k < bands.size(); ++k) bandFrames[k] = MakeBandFrame(bands[k], bandLook);
                staticDrawn = false;
            }
        }   // 가려져 있어도 색·회전·열기는 같이 따라감

        // 크기·자전: 워커가 다 구웠으면 바꿔 끼우고, 아니면 다음 굽기를 시작
        if (baking.valid()) {
            if (baking.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                const auto baked = baking.get();
                if (renderer.ReplaceGeometry(baked, bakingScale, bakingKerr)) {
                    lv.bakedScale = bakingScale;
                    lv.bakedKerr = bakingKerr;
                    staticDrawn = false;
                    Log(L"새 그림으로 바꿈: 크기 %.2f, 자전 %.2f (굽기 %.0fms)", bakingScale, bakingKerr,
                        (now - bakeStart) * 1000);
                }
            }
        } else if (ctrl.NextBake(lv.bakedScale, lv.bakedKerr, bakingScale, bakingKerr)) {
            bakeStart = now;
            baking = BakeInBackground(renderer.GeometrySizes(), bakingScale, bakingKerr, opt.FullLens());
        }

        // 색·밝기 (가벼움), 배경 빛 (화면 전체를 다시 칠하니 0.4초에 한 번만)
        if (renderer.SetLook(ctrl.palette(), ctrl.dim())) staticDrawn = false;
        if (now - lastBg > 0.4 && ctrl.BackgroundChanged()) {
            lastBg = now;
            ctrl.MarkBackgroundPainted();
            renderer.SetTint(ctrl.tint());
            staticDrawn = false;
        }

        // ---- 사건 효과 ---- 정지 그림 단계(절전 등)에서는 쓰지 않음
        if (tier == Tier::Static) {
            lv.pending.clear();
            lv.fx.Clear();
            lv.bandFx.Clear();
            lv.bandFx.SetAmbient(false);
        } else {
            lv.bandFx.SetAmbient(true);   // 잔디 별 반짝임·오늘 별 숨쉬기
            for (const auto& e : lv.pending) {
                lv.fx.Trigger(e.kind, e.n, now);
                lv.bandFx.Trigger(e.kind, e.n, now);
            }
            lv.pending.clear();
            lv.fx.SetAmbient(lv.state.today, now);   // 오늘 contribution 수만큼 감겨 드는 빛
        }

        if (!anyVisible || (tier == Tier::Static && staticDrawn)) {
            SleepUntil(timer, 0.25);   // 그릴 게 없으면 거의 깨지 않음
            continue;
        }

        const double frameStart = clock.Now();
        Rgb fxTint = ctrl.tint(), fxGlow{};
        for (float& c : fxTint) c *= ctrl.dim();
        lv.fx.Build(now, renderer.bakedScale(), fxTint, fxSplats, fxGlow);   // 효과가 없으면 빈 목록
        renderer.SetEffects(fxSplats, fxGlow);
        // 은하수 띠: 사건이 있으면 매 프레임, 반짝임·숨쉬기뿐이면 초당 15번, 자리 잡은 행성만 있으면 초당 10번 (빛 점 자리만),
        //   아무것도 없으면(정지 그림 단계) 그리지 않음 (끝난 직후 한 번은 지움)
        if (!bands.empty()) {
            const BandEffects::Pace pace = lv.bandFx.Activity(now);
            const bool redraw = pace == BandEffects::Pace::Fast ||
                                (pace == BandEffects::Pace::Slow && now - lastBandDraw >= 0.1) ||
                                (pace == BandEffects::Pace::Ambient && now - lastBandDraw >= 1.0 / 15) ||
                                (pace == BandEffects::Pace::None && bandWasActive);
            if (redraw) {
                for (size_t k = 0; k < bands.size(); ++k) lv.bandFx.Build(now, bandFrames[k], ctrl.palette(), bandSplats[k]);
                lastBandDraw = now;
            }
            bandWasActive = pace != BandEffects::Pace::None;
            renderer.SetBandEffects(bandSplats, redraw);
        }
        const HRESULT hr = renderer.DrawAndPresent(ctrl.tw(), visible);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            why = L"GPU 장치를 잃음 (드라이버 업데이트·절전 복귀 등)";
            return End::Restart;
        }
        if (FAILED(hr)) LogHr(L"Present", hr);
        const double work = clock.Now() - frameStart;
        if (tier == Tier::Static) {
            staticDrawn = true;
            SleepUntil(timer, 0.5);   // 정지 그림: 색이 바뀌는 중이어도 초당 2번까지만
            continue;
        }
        quality.ReportFrame(work, now);
        SleepUntil(timer, quality.frameInterval() - (clock.Now() - now));
    }
}

int Run() {
    Live lv;
    lv.opt = ParseOptions();
    const Options& opt = lv.opt;

    lv.state = InitialState(opt);
    lv.fx.SetSStars(SStarsFromRepos(lv.state.repos));
    lv.fx.SetBelt(lv.state.branches);
    const HoleTargets targets = TargetsFromState(lv.state);
    lv.ctrl = std::make_unique<HoleController>(targets);
    lv.bakedScale = targets.scale;
    lv.bakedKerr = SpinToKerr(targets.spin);
    Log(L"시작: %s", Describe(lv.state).c_str());

    if (opt.checkGithub) {   // 확인용: 깃허브 확인을 한 번 (state.json 은 옵션이 없을 때만 저장)
        GithubTriggers t(lv.state, MakeOverrides(opt));
        const GithubState s = t.CheckOnce();
        Log(L"깃허브 확인: %s%s%s", Describe(s).c_str(), s.error.empty() ? L"" : L" — ", Widen(s.error).c_str());
        if (opt.checkGithub == 2) {
            for (const auto& e : t.SelfTestWatch(3)) Log(L"사건 감시 시험: %s x%d", Widen(e.kind).c_str(), e.n);
        }
        return s.error.empty() ? 0 : 1;
    }

    if (opt.checkUpdate) {   // 확인용: 업데이트를 한 번
        std::wstring msg;
        const UpdateResult r = CheckForUpdate(IsInstalledCopy(), msg);
        Log(L"업데이트 확인: %s", msg.c_str());
        return r == UpdateResult::Failed ? 1 : 0;
    }

    if (!opt.snapPath.empty()) {
        Scene scene;
        scene.spin = targets.spin;
        scene.params = {lv.ctrl->palette(), lv.ctrl->dim(), lv.bakedScale, lv.bakedKerr};
        return RunSnapshot(opt, scene, lv.state);
    }

    // 두 번 켜지지 않게
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\github_blackhole_cpp");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        Log(L"이미 실행 중이라 끝냄");
        return 0;
    }

    if (!RegisterHotKey(nullptr, kHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'Q')) {
        Log(L"Ctrl+Alt+Q 등록 실패 (다른 blackhole.exe 가 켜져 있나요?). 끄려면 작업 관리자에서 끄세요");
    }
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);   // 예전 Windows

    Clock clock;
    if (opt.github) {
        lv.triggers = std::make_unique<GithubTriggers>(lv.state, MakeOverrides(opt));
        lv.triggers->Start();
        Log(L"깃허브 확인 시작%s", opt.demo ? L" — 가짜 사건 모드" : L"");
    } else {
        Log(L"깃허브 확인 없이 실행 (--offline): 지금 값으로 고정");
    }
    Updater updater;
    if (opt.github && opt.update && !opt.window && IsInstalledCopy()) updater.Start(GetCurrentThreadId());

    std::vector<double> crashes;
    bool first = true;
    int code = 0;
    for (;;) {
        HWND host = nullptr;
        if (!opt.window) {
            // 바탕화면 뒤 창이 생길 때까지 기다림 (부팅 직후·탐색기 재시작 중엔 잠깐 없음)
            const double until = clock.Now() + (first ? 60 : 600);
            while (!(host = FindWallpaperHost()) && clock.Now() < until) {
                if (!PumpMessages()) goto done;
                SleepUntil(timer, 2.0);
            }
            if (!host) {
                Log(L"바탕화면 뒤 창(WorkerW)을 찾지 못해서 끝냄");
                if (first) MessageBoxW(nullptr, L"바탕화면 뒤 창(WorkerW)을 찾지 못했어요.", L"블랙홀", MB_ICONERROR);
                code = 1;
                break;
            }
        }
        std::wstring why;
        const End end = RunSession(lv, host, timer, clock, why);
        if (end == End::Quit) {
            Log(g_relaunch ? L"새 exe 로 다시 켬" : L"끝냄");
            break;
        }
        const double now = clock.Now();
        if (end == End::Fail) {
            std::erase_if(crashes, [&](double t) { return now - t > 600; });
            crashes.push_back(now);
            Log(L"%s, 5초 뒤 다시 시작", why.empty() ? L"실패" : why.c_str());
            if (crashes.size() >= kCrashLimit || opt.window) {
                Log(L"계속 실패해서 끝냄");
                code = 1;
                break;
            }
            SleepUntil(timer, 5.0);
        } else {
            Log(L"%s → 다시 붙임", why.c_str());
            SleepUntil(timer, 2.0);
        }
        first = false;
    }
done:
    UnregisterHotKey(nullptr, kHotkeyId);
    if (!opt.window) RefreshWallpaper();
    if (timer) CloseHandle(timer);
    if (mutex) CloseHandle(mutex);
    if (g_relaunch) RelaunchSelf();   // 이미 실행 중 확인(mutex)을 놓은 뒤에 켬
    return code;
}

}  // namespace
}  // namespace bh

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    return bh::Run();
}
