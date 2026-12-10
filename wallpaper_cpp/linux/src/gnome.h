#pragma once
// GNOME 배경화면 설정 (blackhole_linux.py 와 같은 파일·설정을 씀 → 두 판을 섞어 써도 됨)
#include <optional>
#include <string>
#include <utility>

namespace bh::lnx {

std::string DataDir();                         // ~/.local/share/github_blackhole
std::pair<int, int> ScreenSize();              // 가장 큰 모니터 (xrandr). 못 찾으면 1920x1080
void BackupOriginal();                         // 처음 한 번만 원래 배경화면 설정을 저장
bool RestoreOriginal();                        // 저장한 설정으로 되돌림
bool SetWallpaper(const std::string& pngPath); // picture-uri(-dark) 에 지정
bool HanabiSetVideo(const std::string& path, std::string& err);   // Hanabi 확장의 영상으로 지정
void RemoveOld(const std::string& prefix, const std::string& keep);   // DataDir 의 예전 파일 지우기

}  // namespace bh::lnx
