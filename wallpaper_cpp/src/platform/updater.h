#pragma once
// 새 blackhole.exe 가 'wallpaper' 릴리스에 올라오면 스스로 바꿔 끼우고 다시 켬
//   설치된 exe (%LOCALAPPDATA%\Programs\github_blackhole\blackhole.exe) 로 켰을 때만 (빌드 폴더의 exe 는 건드리지 않음)
//   켜고 2분 뒤, 그 뒤로 6시간마다 확인
//   릴리스가 알려 주는 SHA-256(digest)이 지금 exe 와 다르면 받아서, 받은 파일의 SHA-256 이 같은지 확인한 뒤에만 바꿈
//   토큰 없이 부름 (공개 저장소). 보내는 곳: api.github.com, github.com (+ 거기서 넘겨주는 다운로드 주소)
#include <windows.h>

#include <atomic>
#include <string>
#include <thread>

namespace bh {

constexpr UINT WM_BH_UPDATED = WM_APP + 7;   // 바꿔 끼운 뒤 main 스레드에 보내는 메시지

enum class UpdateResult { UpToDate, Replaced, Downloaded, Failed };

// 한 번 확인. replace=false 면 받아서 확인만 하고 바꾸지 않음 (시험용). msg 에 기록할 설명
UpdateResult CheckForUpdate(bool replace, std::wstring& msg);
std::wstring ExePath();
bool IsInstalledCopy();     // 지금 exe 가 설치된 자리에 있는지
bool RelaunchSelf();        // 같은 명령줄로 (바뀐) exe 를 다시 켬

class Updater {
public:
    Updater() = default;
    ~Updater();
    Updater(const Updater&) = delete;
    Updater& operator=(const Updater&) = delete;

    // 낮은 우선순위 스레드에서 확인 시작. 바꿔 끼우면 notifyThread 에 WM_BH_UPDATED
    void Start(DWORD notifyThread);

private:
    void Run();
    bool Wait(double seconds);   // 끝내라고 하면 false

    HANDLE wake_ = nullptr;
    std::atomic<bool> stop_{false};
    std::thread worker_;
    DWORD notify_ = 0;
};

}  // namespace bh
