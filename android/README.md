# 블랙홀 Android 라이브 배경화면

폰 홈 화면·잠금화면에서 **움직이는** 블랙홀. Windows C++ 배경화면(`wallpaper_cpp/`)과 같은 물리·장면 코드를 NDK로 그대로 빌드하고, Direct3D 11 셰이더를 OpenGL ES 3.0으로 옮겨서 그린다.

- 원반이 돌고, 빛이 휘고, 언어 색이 섞인다 (PC 배경화면과 같은 계산).
- 최근 7일 contribution으로 크기, 연속 작업 일수로 자전, 쉰 시간으로 식음이 바뀐다.
- 새로 받은 값에서 contribution이 늘었으면 그만큼 커밋 빛 효과가 난다. 오늘 contribution 수만큼 빛이 감겨 든다.
- 토큰이 필요 없다. 저장소 Actions가 6시간마다 `output` 브랜치에 올리는 공개 `status.json`만 받는다.

## 구조

```
Kotlin (app/src/main/java)                    C++ (app/src/main/cpp + ../wallpaper_cpp/src)
──────────────────────────                    ─────────────────────────────────────────────
BlackholeWallpaperService.Engine  ──JNI──▶  WallpaperEngine  (렌더 스레드 하나)
  화면 생김/없어짐, 보임/숨김                     ├ EGL: ANativeWindow 위 GLES 3.0
  설정·절전 모드 → 옵션                          ├ LiveScene        (src/gles, 리눅스 판과 같이 씀)
  status.json → 상태 JSON                        │   ├ HoleController / HoleEffects  (src/scene, Windows 판과 같음)
StatusRepository (30분마다, 보일 때만)            │   ├ BakeGeometry: 빛 길 계산      (src/physics, Windows 판과 같음)
SettingsActivity (깃허브 아이디·화질)             │   └ GlesRenderer: hole.hlsl 을 GLSL 로 한 줄씩 옮긴 것
                                                └ 화면의 60% 해상도로 그리고 glBlitFramebuffer 로 늘려 붙임
```

- 숨겨지면 렌더 스레드가 멈춘다 (CPU·GPU 0).
- 크기·자전이 바뀌면 새 그림을 워커 스레드에서 굽고 다 되면 바꿔 끼운다. 그리는 쪽은 멈추지 않는다.
- 절전 모드에서는 초당 15번, 효과 끔.
- 화면이 없어졌다 같은 크기로 다시 생기면 다시 굽지 않는다.

## 빌드

이 저장소를 만든 환경에서는 Android SDK를 받을 수 없어서 APK를 직접 빌드하지 못했다. 아래로 빌드한다.

1. Android Studio(Ladybug 이상)에서 `android/` 폴더를 연다. 저장소 전체가 아니라 `android/`다.
2. SDK Manager에서 **NDK 27.2.12479018**과 **CMake 3.22.1**을 설치한다. 처음 동기화할 때 Studio가 설치하라고 알려 준다.
3. 폰을 USB 디버깅으로 연결하고 ▶ 실행. 또는 `./gradlew assembleRelease` 후 `app/build/outputs/apk/release/app-release.apk`를 설치한다. 디버그 키로 서명되어 바로 설치된다.
4. 앱을 열어 깃허브 아이디를 넣고 **지금 받기** → **배경화면으로 설정**.

필요 사항: Android 8.0(API 26) 이상, OpenGL ES 3.0. 2018년 이후 폰은 거의 다 된다.

포크했다면 `app/src/main/res/values/strings.xml`의 `default_login`과 `app/build.gradle.kts`의 `applicationId`를 바꿔도 된다. 안 바꿔도 앱에서 아이디를 넣으면 된다.

## 설정

| 항목 | 기본 | 설명 |
| --- | --- | --- |
| 깃허브 아이디 | `default_login` | `github_blackhole`을 포크하고 Actions를 돌린 계정 |
| 화질 | 보통 | 화면 대비 그리는 해상도. 가볍게 45%, 보통 60%, 선명하게 80% |
| 부드럽게 | 켬 | 초당 30번. 끄면 20번 |
| 빛 효과 | 켬 | 커밋·오늘 contribution 빛 |
| 블랙홀 높이 | 60% | 시계·위젯과 겹치지 않게 조절 |

## status.json

`tools/make_profile.py`가 만든다. 앱이 쓰는 값:

| 키 | 쓰는 곳 |
| --- | --- |
| `languages` | 원반 색 |
| `contributions_7d` | 크기. 지난번보다 늘면 커밋 빛 효과 |
| `streak` | 자전 빠르기 |
| `idle_h` + (지금 − `updated_at`) | 식음. 폰에서도 시간이 지나면 식는다 |
| `today` (`date`가 오늘일 때) | 감겨 드는 빛 |

`streak`·`idle_h`·`today`가 없는 예전 `status.json`이면 기본값(0)으로 그린다. 워크플로가 한 번 다시 돌면 생긴다.

## 확인한 것

APK는 빌드하지 못했지만, 아래는 이 저장소에서 확인했다.

- **GLES 렌더러 = Python 판**: 같은 엔진을 리눅스 EGL(Mesa llvmpipe)로 돌려서 `wallpaper_cpp/tests/compare_*.py --exe`로 비교했다. D3D 판과 같은 수준으로 일치한다.

  | 조건 | PSNR |
  | --- | --- |
  | Python 85% / Kotlin 15%, 39 contribution, 스트릭 105일, 864px | 57.4 dB (평균 차 0.12/255) |
  | TypeScript / Rust / Shell, 5, 120시간 쉼, 600px | 59.8 dB |
  | Go, 70, 스트릭 6일, 30시간 쉼, 1080px | 56.8 dB |
  | 커밋 3개 효과 (t=3.6초) | 49.9 dB |
  | 머지 효과 (t=2.4초) | 48.9 dB |
  | 릴리스 효과 (t=1.7초) | 45.1 dB |
  | 오늘 12 contribution 빛 | 52.2 dB |
  | 위 효과 모두 | 44.9 dB |

- **WallpaperEngine 스레드 처리**: `app/src/main/cpp/tests/host_engine_test.cpp`가 창 대신 pbuffer로 같은 엔진을 돌린다. 숨기면 멈춤, 화면 없어짐(기다렸다 돌아옴), 같은 크기 화면 다시 붙이기(다시 굽지 않음), 돌리기, 옵션 바꾸기, 보이는 채로 지우기를 모두 통과했다. 큰 화면(1440×3200)을 굽는 중에 화면이 없어져도 `SetWindow(nullptr)`가 바로 돌아오고(전에는 굽기가 끝날 때까지 메인 스레드가 기다려서 ANR 위험), 굽는 중에 엔진을 지우면 굽기를 취소하고 바로 끝나며, 같은 크기 엔진을 새로 만들면(미리보기 → 실제 배경화면) 다시 굽지 않는 것도 시험한다. CI가 PR마다 돌린다.
- **Kotlin**: Robolectric `android-all`(Android 15 API)로 컴파일된다. JNI 함수 이름과 시그니처가 C++ 쪽과 맞는다.
- **C++ (Android 모드)**: `__ANDROID__`를 켜고 JNI·ANativeWindow 선언만 둔 채 문법 검사를 통과했다.

폰에서 실제로 돌려 보지는 못했다. 기기마다 다를 수 있는 부분은 GPU 셰이더 정밀도(`highp` 필수)와 실제 프레임 속도다.

## 리눅스에서 엔진 시험

```bash
sudo apt install cmake ninja-build g++ libegl-dev libgles-dev libegl-mesa0
cmake -S wallpaper_cpp/linux -B build_linux -G Ninja && cmake --build build_linux
g++ -std=c++20 -O2 -Iwallpaper_cpp/src -Iandroid/app/src/main/cpp -Ibuild_linux/gles_gen \
    android/app/src/main/cpp/tests/host_engine_test.cpp android/app/src/main/cpp/wallpaper_engine.cpp \
    build_linux/libbh_core.a -lEGL -lGLESv2 -lpthread -o host_engine_test && ./host_engine_test
```
