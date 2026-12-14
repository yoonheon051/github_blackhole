# 블랙홀 배경화면 — C++ / Direct3D 11 판

예전 `blackhole.py`(Python + numpy, 지금은 지움)의 Windows 움직이는 배경화면을 GPU 로 그리도록 옮긴 판. **Python 없이 exe 하나**로 돈다.
이제 Windows 배경화면은 이 판 하나뿐이다. 빌드한 exe 는 [`wallpaper` 릴리스](../../../releases/tag/wallpaper)에 올라간다 (`.github/workflows/wallpaper_exe.yml`).
목표는 **PC 를 무겁게 하지 않는 것**: CPU 는 거의 쓰지 않고, 내장 GPU 로 블랙홀 영역만 그린다.

> **7단계까지 끝**: 블랙홀 모양은 Python 판(`render.py`)과 같고 (검은 배경 비교 PSNR 57dB, 평균 차이 0.1/255),
> 깃허브 상태(언어 색·contribution 크기·스트릭 회전·쉰 시간 열기)를 켜 둔 채로 부드럽게 반영하며,
> 사건 효과(커밋 빛 유입·PR·릴리스 플레어·오늘의 빛)도 Python 판(`effects.py`)과 같은 모습으로 그린다 (PSNR 45~52dB).
> 깃허브 확인(`triggers.py`)도 C++ 로 옮겨서 Python 판과 같은 값을 낸다. 깃허브 로그인은 gh CLI 의 것을 씀.

## 빌드

Visual Studio 2022 (또는 Build Tools) 의 "C++를 사용한 데스크톱 개발" 이 필요하다. CMake 는 그 안에 들어 있다.

```powershell
cmake --preset vs2022
cmake --build --preset release
```

결과: `%LOCALAPPDATA%\github_blackhole\build_cpp\Release\blackhole.exe` (약 570KB, 다른 파일 필요 없음)

빌드 폴더를 OneDrive 밖에 두는 이유: 저장소가 OneDrive 안에 있으면 동기화가 빌드 파일을 붙잡아서 CMake 가 멈춤.
`CMakeLists.txt` 를 고친 뒤 설정 단계에서 CMake 가 오류 없이 죽으면(종료 코드 -1073740791) `cmake --preset vs2022 --fresh` 로 다시 설정.

## 실행

```powershell
& "$env:LOCALAPPDATA\github_blackhole\build_cpp\Release\blackhole.exe"            # 바탕화면 아이콘 뒤에 (끄기: Ctrl+Alt+Q)
& "$env:LOCALAPPDATA\github_blackhole\build_cpp\Release\blackhole.exe" --window   # 보통 창에 (확인용)
```

깃허브 값은 [gh CLI](https://cli.github.com/) 로그인(`gh auth login`)을 씀 → 아래 '깃허브 확인'. gh 가 없거나 로그인이 안 돼 있으면 지난번 값(`state.json`)으로 고정해서 그냥 돈다.

### 로그인할 때 자동으로 켜기

```powershell
.\wallpaper_cpp\tools\set_startup.ps1           # exe 를 %LOCALAPPDATA%\Programs\github_blackhole 에 복사하고 시작 프로그램 등록
.\wallpaper_cpp\tools\set_startup.ps1 -Off      # 자동 실행 끔
```

exe 는 `wallpaper_cpp\bin\blackhole.exe`(릴리스에서 받았거나 빌드 결과를 복사해 둔 것, git 에는 안 올림) → 없으면 빌드 폴더의 것을 복사한다. 새로 빌드한 뒤 바꾸려면 배경화면을 끄고 다시 돌린다.

| 옵션 | 설명 |
|---|---|
| `--window` | 바탕화면 대신 보통 창에 그림 |
| `--lang Python:3,Kotlin:1` | 색 (없으면 `%LOCALAPPDATA%\github_blackhole\state.json`, 마지막 깃허브 확인 값) |
| `--contrib 40` | 최근 7일 contribution 수 → 크기 |
| `--streak 10` | 연속 작업 일수 → 회전 속도·블랙홀 자전 |
| `--idle 120` | 마지막 활동 뒤 지난 시간 → 원반이 식는 정도 |
| `--today 8` | 오늘 contribution |
| `--demo` | 깃허브 사건 대신 몇 초마다 가짜 사건(커밋·머지·릴리스) (확인용) |
| `--offline` | 깃허브를 확인하지 않음 → 켤 때 값으로 고정 (`--no-bridge` 도 같은 뜻으로 받음) |
| `--check-github [watch]` | 깃허브 확인을 한 번 하고 기록에 남긴 뒤 끝. `watch` 면 사건 감시 시험도 (확인용) |
| `--fps 30` | 기본 품질의 초당 프레임 |
| `--force-warp` | GPU 대신 WARP(CPU)로 그림. GPU 없는 PC 흉내 |
| `--blit` | flip 대신 blit 스왑체인 (flip 이 바탕화면에서 안 보일 때) |
| `--no-layered` | 바탕화면 자식 창을 layered 로 만들지 않음 (Windows 11 24H2 이전 확인용) |
| `--seconds 30` | 30초 뒤 스스로 끝냄 (부하 측정용) |
| `--snapshot a.bmp [--size 864] [--t 1.3] [--black] [--dump-geometry]` | 블랙홀 하나를 BMP 로 저장하고 끝 (비교용) |
| `--fx commit:3,merge:1` (스냅숏과 같이) | 0초에 사건을 일으키고 t 초 뒤 효과까지 그림. `--today 12` 면 오늘의 빛도 |
| `--fx-rand 파일` (스냅숏과 같이) | 효과 모양을 정하는 난수를 Python 이 뽑은 값(한 줄에 하나)으로 → 같은 모양 (비교용) |
| `--snapshot a.bmp --desktop 1920x1080 [--taskbar 48] [--fake-calendar]` | 바탕화면 전체(배경 + 블랙홀 + 은하수 띠)를 BMP 로. `--fx` 를 같이 주면 띠 사건 효과도. 잔디를 아직 모르면 가짜 잔디 |
| `--no-band` | 은하수 띠를 그리지 않음 |
| `--flat-band` | 은하수를 비스듬히 그리지 않고 작업표시줄 위 얇은 띠로 (별자리 선 포함) |
| `--no-einstein` | 비스듬한 은하수를 블랙홀 바로 뒤로 옮기지 않고, 렌즈도 블랙홀 정사각형 안에만 (아인슈타인 고리 없음) |

기록: `%LOCALAPPDATA%\github_blackhole\blackhole_cpp.log` (1분마다 CPU 사용량도 남김)

## 깃허브 확인 (5·7단계)

```
워커 스레드 (가장 낮은 우선순위, 거의 늘 잠듦)                    화면 스레드
  15분마다  contribution·언어·잔디(스트릭·쉰 시간·오늘)  ─┐
  1분마다   최근 푸시한 저장소 10개 → 새 커밋·머지·릴리스  ─┼─▶ 값·사건 (잠금) ─▶ 1초마다 복사 ─▶ HoleController / 효과
  사건 뒤 45초   위 값 다시 확인                          ─┘
        └─ 성공하면 state.json 저장 (Python 판과 같은 모양 → 다음에 켤 때 바로 그 값)
```

- `github/triggers.*` 는 예전 Python 판 `triggers.py` 의 `Triggers`·`RepoWatcher` 를 옮긴 것. 지금은 감시·사건 판단은 C++ 에만 있고, 계산(언어 점수·고르기, 스트릭·쉰 시간)은 `github/github_calc.*` 에 두어 리눅스 판과 같이 쓰며 `triggers.py` 와 같은 값을 냄 (`tests/check_parity.py`)
  - 색: 최근 7일 동안 내가 남긴 contribution(커밋·이슈·PR·리뷰)을 저장소 주 언어별로 하나씩 셈. 언어를 알 수 있는 게 없으면 30일.
    질의와 점수 계산은 `github/contrib_languages.*` (플랫폼과 무관, 리눅스 판도 같이 씀)
- `net/github_client.*`: Python 판은 깃허브를 부를 때마다 `gh.exe` 를 새로 켰지만(1분마다 여러 번), 여기서는 WinHTTP 로 api.github.com 을 직접 부르고 연결을 다시 씀.
  `gh` 는 켤 때 로그인 토큰을 받으려고 한 번만 켬 (`gh auth token`, 환경 변수 `GH_TOKEN`·`GITHUB_TOKEN` 이 있으면 그것). 토큰은 메모리에만 두고 기록·파일에 남기지 않음. 토큰이 거절되면(401) 다음 확인 때 다시 받음
- 깃허브 확인이 실패해도 블랙홀은 지금 값으로 계속 돎. 실패·회복은 기록에 한 줄씩
- 옵션(`--lang` 등)으로 준 값은 고정, 그때는 `state.json` 에 저장하지 않음 (Python 판과 같음)
- 받은 값은 `scene/hole_controller.*` 가 Python 판 `HoleController` 와 같은 방식으로 부드럽게 반영
  - 색: 1.5초 시간 상수로 섞음. 배경의 언어 색 빛은 셰이더가 계산해서 배경 그림을 다시 만들지 않음
  - 회전 3초, 열기 4초 (0.02 단위)
  - 크기·자전: 새 그림 굽기(864px 약 0.5초)를 낮은 우선순위 워커 스레드에서 하고, 다 되면 바꿔 끼움. 차이가 크면 서너 번, 작으면 조금씩 여러 번
- 끌 때 깃허브 요청 중이면 그 요청이 끝날 때까지(최대 30초) 기다렸다가 프로세스가 끝남 (배경화면은 먼저 되돌려 둠)

Python 판과 값 비교 (같은 때 둘 다 확인, gh 로그인 필요):

```powershell
python wallpaper_cpp\tests\compare_triggers.py
```

2026-12-10: contribution 41 · 스트릭 105일 · 쉰 시간 0 · 오늘 8 · 언어 Python 85%·Kotlin 15% 로 모두 같음.
사건 감시는 `--check-github watch` 로 확인 (가장 최근 저장소의 최근 커밋 3개를 못 본 것으로 되돌리면 `commit` 사건이 나옴.
그 3개가 다른 사람 커밋이라 Python 규칙대로 `commit x1`). 실제 푸시로 확인하지는 않음.

## 사건 효과 (6단계)

`effects.py` 의 `HoleEffects` 를 `scene/effects.*` 로 옮김. 깃허브 사건마다:

| 사건 | 효과 |
|---|---|
| 커밋 n개 (최대 8) · 새 저장소 (6) | 가스 덩어리가 원반을 따라 감겨 들다 ISCO 를 넘으면 곤두박질, 붉어지며 지평선 앞에서 사라짐 (약 5초) |
| PR 머지 | 원반 안쪽에서 밝은 점이 빠르게 돎. 다가올 때 밝고 푸르게, 멀어질 때 어둡고 붉게 (7초), 빛 고리도 같이 은은하게 |
| 릴리스 | 더 밝은 점 둘이 반대편에서 (10초) |
| 오늘 contribution n개 (최대 24) | 작은 빛 조각 n개가 1분 남짓 걸려 천천히 감겨 들고, 안쪽 끝에 닿으면 바깥에서 다시 |

- CPU 는 매 프레임 '빛 점 목록'만 만듦 (점 하나 = 가우스 하나, 많아야 몇천 개). 칠하는 건 GPU: 점마다 3σ 크기의 작은 사각형을 더하기 블렌딩으로 블랙홀 위에 얹음 (`shaders/fx.hlsl`). 플레어 때 빛 고리 둘레 빛은 `hole.hlsl` 이 같이 계산
- 효과가 없으면 아무것도 하지 않음. 블랙홀 영역은 어차피 매 프레임 다시 그리므로 효과 때문에 그리는 범위가 늘지 않음
- Python 은 효과를 반 해상도로 계산해 2배로 키우지만, C++ 은 제 해상도로 그려서 가장자리가 더 매끄러움
- 모든 모니터의 블랙홀이 같은 효과를 씀 (Python 판은 모니터마다 난수가 달랐음)
- 정지 그림 단계(절전 모드 등)에서는 효과를 쓰지 않음

효과 비교 (Python 이 뽑은 난수를 C++ 에 그대로 넘겨서 같은 모양으로, 검은 배경, 864px):

```powershell
python wallpaper_cpp\tests\compare_effects.py --out $env:TEMP\bh_fx --fx commit:3 --t 3.6
python wallpaper_cpp\tests\compare_effects.py --out $env:TEMP\bh_fx --today 12 --t 3.0
```

| 조건 | PSNR | 평균 차이 |
|---|---|---|
| 커밋 3개, 3.6초 뒤 | 49.9 dB | 0.18/255 |
| PR 머지, 2.4초 뒤 | 48.9 dB | 0.20/255 |
| 릴리스, 1.7초 뒤 | 45.1 dB | 0.26/255 |
| 오늘 12개, 3초 뒤 | 52.1 dB | 0.15/255 |
| 커밋 3개 + 릴리스 + 오늘 5개, 60시간 쉼(식음), 3초 뒤 | 44.7 dB | 0.28/255 |

차이는 거의 다 빛 점 가장자리 (Python 의 반 해상도 계단).

## 은하수 띠 (8단계)

<img src="../docs/galaxy_band.png" width="100%" alt="은하수 띠: 평소 모습과 사건 효과">

잔디 1년치(53주 × 7일)를 실제 은하수처럼 모니터를 비스듬히 가로지르는 띠로 깐다 (왼쪽 아래 = 1년 전, 오른쪽 위 = 오늘). 블랙홀 배경화면의 한 층이라 프로세스·창이 늘지 않는다 (`scene/galaxy_band.*`).

- 띠는 자기 좌표(길이 × 두께)로 한 번 그려 두고, 셰이더가 각도만큼 돌려 읽는다 (이웃 네 칸 섞기). 배경과 같은 단계에서 섞으므로 블랙홀 렌즈에 같이 휜다.
- 모양: 흐린 별 무리가 가운데에 몰리고, 활동이 많은 때일수록 밝고 촘촘하다. 가장 바빴던 때가 따뜻한 은하 중심부, 가운데에는 끊겼다 이어지는 암흑대(잔디 별은 그 앞에 있어 가려지지 않음).
- 움직이는 빛은 빛 점들이 실제로 덮는 사각형만 다시 그린다. 평소에 도는 위성은 작은 사각형 하나라, 띠가 화면을 가로질러도 부하가 늘지 않는다.
- 아인슈타인 고리: 띠 가운데 줄이 모니터마다 블랙홀 중심을 지나고, 블랙홀 렌즈를 화면 전체에 건다. 은하수가 그림자 둘레에 고리로 감기고 고리 안쪽에는 뒤집힌 상이 보인다.
  - 원래 하늘 자리 = `b − D·α(b)` (`physics/sky_lens.*`). α 는 빛 궤도 표, D 는 관찰자 거리 `LENS_A`(블랙홀 정사각형 안 렌즈와 같은 값)
  - 배경 셰이더가 픽셀마다 가장 가까운 블랙홀의 렌즈 표(`gLensTable`, 1D)를 읽어 휜 자리의 하늘을 읽고, 정사각형 안은 가장자리에서 꺼지지 않게 구운 렌즈로 이어 그림 (`BakeGeometry(…, fullLens)`)
  - 유성·위성 같은 움직이는 빛도 휜 하늘 자리로 옮김. 배경은 화면 전체를 다시 칠할 때만 계산해서 평소 부하는 그대로
  - `--no-einstein` 이면 예전처럼
- `--flat-band`: 예전처럼 작업표시줄 바로 위, 모니터 너비 전체에 얇은 별 띠 (아래 표의 별자리 선은 이 모양에서만).

| 깃허브 | 띠 |
|---|---|
| 하루 contribution | 별 하나. 0 이면 어두운 먼지(절반쯤만), 1~4단계(깃허브 잔디와 같은 4분위)면 희미한 별 → 밝은 별 → 둘레에 작은 별이 붙은 성단. 별 색은 흰빛에 언어 색을 조금 섞음 |
| 활동이 많은 주 | 그 뒤로 언어 색 성운과 은은한 은하수 빛 |
| 스트릭 | 이어진 날들을 별자리 선으로 (주마다 가장 밝은 별을 중심으로 잇고, 주의 중심끼리 차례로). 오래된 주일수록 흐림 |
| 스트릭 7일 이상 | 오늘 별 둘레를 위성이 돎 (10초에 한 바퀴) |
| 오래 쉼 | 블랙홀 원반과 같은 열기 값으로 별이 붉고 어두워짐 |
| 커밋 | 띠 위쪽에서 오늘 별로 유성우가 떨어지고, 닿으면 반짝 (커밋 수만큼, 최대 6) |
| PR 머지 | 오늘 별에서 초신성 → 퍼지는 껍질 → 언어 색 성운이 피었다 사라짐 (9초) |
| 릴리스 | 혜성이 긴 꼬리를 끌며 띠를 가로지름 (8초) |
| 새 저장소 | 먼지가 감겨 들어 고리 두른 행성이 생기고, 1분쯤 있다가 사라짐 |

블랙홀 사건 효과(6단계)와 같이 일어난다. 잔디는 15분마다 하는 스트릭 확인과 같은 질의에서 받아 `state.json` 의 `calendar_start`·`calendar` 에 저장한다 (다른 판은 이 두 값을 모른 척함).

가볍게 그리는 방법:
- **멈춰 있는 부분은 가끔 한 번**: 별·성운·별자리는 잔디·스트릭·언어·열기(20칸)가 바뀔 때만 CPU 로 그려(1920×81 에 약 15ms) 텍스처로 올리고, 배경 셰이더가 우주 배경과 같이 읽는다. 블랙홀 렌즈에 비친 띠도 같이 휜다. 매 프레임 비용은 없다
- **움직이는 부분만 빛 점으로**: 사건이 있으면 매 프레임, 위성만 돌면 초당 10번, 아무것도 없으면 띠를 다시 그리지 않는다 (`shaders/band.hlsl`, 픽셀 셰이더는 사건 효과와 같이 씀). 다시 그릴 때도 띠 + 그 위 띠 높이만큼만 `Present1` 에 알린다
- 모니터가 가려지면 띠도 멈추고, 정지 그림 단계에서는 움직이는 부분을 끈다

확인 (바탕화면 전체 스냅숏):

```powershell
& "$env:LOCALAPPDATA\github_blackhole\build_cpp\Release\blackhole.exe" --snapshot $env:TEMP\band.bmp --desktop 1920x1080 --fx merge:1 --t 1.0 --offline
```

## Python 판과 같은 모습 유지

- `src/physics/` 는 `render.py` 의 `_photon_table`·`_disk_textures`·`_build` 를 그대로 옮긴 것. 설정값은 `physics/constants.h`
- 원반 무늬는 numpy 난수로 만든 노이즈라 C++ 난수로는 같은 무늬가 안 나옴 → `tools/gen_disk_noise.py` 가
  Python 노이즈의 낮은 주파수 성분(무늬를 정하는 부분)만 `physics/disk_noise_data.h` 로 뽑아 둠
- `render.py` 설정값·무늬를 바꾸면: `constants.h` 를 같이 고치고, `gen_disk_noise.py` 를 다시 돌린 뒤 비교

```powershell
python wallpaper_cpp\tests\compare_python.py --out $env:TEMP\bh_cmp                    # 기본: state.json 과 비슷한 조건
python wallpaper_cpp\tests\compare_python.py --out $env:TEMP\bh_cmp --lang "TypeScript:2,Rust:1,Shell:1" --idle 120 --streak 0
```

검은 배경 위 블랙홀만 비교 (배경 별 배치는 난수가 달라서 다름):

| 조건 | PSNR | 평균 차이 |
|---|---|---|
| Python 85%·Kotlin 15%, contribution 39, 스트릭 105일(자전 0.75), 864px | 57.2 dB | 0.12/255 |
| TypeScript·Rust·Shell, contribution 5, 자전 없음, 120시간 쉼(식음), 600px | 59.5 dB | 0.07/255 |
| Go, contribution 70(최대), 스트릭 6일, 30시간 쉼, 1080px | 56.7 dB | 0.14/255 |

## 가볍게 만드는 장치

- **무거운 계산은 켤 때 한 번**: 빛 길 계산은 CPU 로 한 번 구워(864px 에 약 0.5초. 원반 흐림을 줄 단위로 계산해서 전의 1.3초에서 줄임, 결과는 비트까지 같음) GPU 텍스처로 올리고, CPU 쪽 사본은 바로 버림. 해상도가 같은 모니터끼리는 같이 씀
- **매 프레임은 셰이더 하나**: 원반 무늬 회전, 언어 색 섞기, 합성, 별빛 휜 배경을 블랙홀 정사각형 안에서만
- **내장 GPU 를 고름**: 내장 + 외장 GPU 노트북에서 `DXGI_GPU_PREFERENCE_MINIMUM_POWER` → 외장 GPU 가 깨지 않음
- **바뀐 곳만 그림**: 배경은 처음 한 번만 화면 전체에 칠하고, `Present1` 에 블랙홀 영역만 알려 DWM 합성도 줄임
- **가려지면 멈춤**: 최대화·전체화면 창이 덮은 모니터는 그리지 않음. 전부 가려지면 거의 깨지 않음
- **품질 단계**: 기본(30fps) → 낮춤(15fps: WARP·배터리) → 정지 그림(절전 모드, 또는 프레임이 2초 넘게 계속 밀릴 때). 느려서 낮춘 단계는 60초 뒤 한 단계 다시 올려 보고, 올리자마자 또 밀리면 기다리는 시간을 두 배로 (최대 30분). 시험: `tests/quality_test.cpp`
- **잠들어서 기다림**: 고해상도 대기 타이머 + `MsgWaitForMultipleObjectsEx` (바쁜 루프 없음)
- **셰이더는 빌드 때 컴파일**: 실행 중 d3dcompiler DLL 을 올리지 않음
- **사건 효과는 있을 때만**: 빛 점 목록이 비면 효과 그리기를 건너뜀. 정지 그림 단계에서는 효과를 끔
- **은하수 띠는 멈춰 있는 그림 + 가끔 빛 점**: 깃허브 값이 바뀔 때만 다시 그리고, 움직이는 게 없으면 띠 영역을 건드리지 않음 (8단계)

## 측정 (Intel Iris Xe + MX450 노트북, Windows 11 빌드 26300, 모니터 1920×1080 ×2)

| | CPU (한 코어 기준) | GPU 3D | 메모리 (private) |
|---|---|---|---|
| 바탕화면 모드, 두 모니터 모두 보임 (6초 표본) | 2.5% | 6.1% | 76MB |
| 바탕화면 모드, 45초 평균 (켜는 비용 포함) | 2.2% | – | 76MB |
| 창 모드 1280×800 | – | – | 54MB |
| WARP (`--force-warp`, 창 모드 1280×800) | 55% (3단계 때, 15fps 유지, 굽기 포함 20초 평균) · 6단계 때 135% (아래 참고) | – | – |
| 창 모드, 실제 깃허브 확인 (7단계, 켜고 1분 / 그다음 30초) | 3.4% / 2.6% (첫 1분은 저장소 10개 기준 잡기·굽기 포함) | 2.3% | 58MB (Python 다리 19MB 는 없어짐) |
| 상태가 크게 바뀐 직후 (크기·자전 다시 굽기 7번, 약 13초) | 한 코어 약 85% (낮은 우선순위 워커) | – | 굽는 동안 최대 126MB |
| 창 모드, 효과 없음 (6단계, 60초 평균) | 2.8% | 2.3% | 55MB |
| 창 모드, 가짜 사건 계속 + 오늘의 빛 24개 (60초 평균) | 3.0% | 2.3% (최대 2.5%) | 55MB |

- 메모리는 대부분 GPU 자원(내장 GPU 는 시스템 메모리를 씀): 스왑체인 2장 33MB, 배경 17MB, 구운 블랙홀 24MB, 원반 무늬 5MB
- 켤 때 굽는 동안 잠깐 메모리가 늘어남 (바탕화면 모드 최대 약 290MB, 끝나면 돌려줌)
- 기본 설정(flip 스왑체인 + layered 자식 창)으로 24H2 이후 바탕화면 아이콘 뒤에 잘 보임. `--blit` 은 이 PC 에선 필요 없었음
- 참고: Python 판은 README 기준 모니터 1대에 한 코어의 약 60%, 메모리 약 78MB
- 6단계 측정은 PC 가 3단계 때보다 느린 상태(CPU 가 정격의 57~77% 속도)에서 함 → 같은 창 모드 기본이 1.7~2.2% 에서 2.8% 로 보임.
  효과가 더하는 부하는 같은 조건 비교로 한 코어의 0.2~0.7%
- WARP: 5단계에서 배경 빛을 셰이더로 옮기면서 별빛 휘기 4점마다 빛을 계산해 WARP 부하가 크게 늘었던 것을 6단계에서 고침
  (가운데 한 번만 계산). 같은 느린 상태에서 252% → 135%, 빛 계산을 아예 빼도 116% 라서 빛이 더하는 몫은 약 20%포인트.
  위 표의 55% 는 3단계 때(PC 가 빠른 상태) 값

## OpenGL ES 3.0 판 (리눅스·프로필 GIF)

`src/gles/` 는 D3D11 렌더러와 HLSL 셰이더를 GLES 3.0 / GLSL ES 3.00 으로 옮긴 것. 물리(`src/physics`)·장면(`src/scene`)은 그대로 씀.
`linux/` 가 이 렌더러를 EGL(화면 없이)로 돌림
(`blackhole_linux`: GNOME 정지 배경·Hanabi 영상, `blackhole_profile_frames`: 프로필 GIF 프레임(`tools/make_profile.py`가 씀), `blackhole_gles_snapshot`: Python 판과 비교용).

- `gles_renderer.*`: 배경 → 블랙홀 → 효과 빛 점을 매 프레임 그림판 전체에 그림. GL 은 왼쪽 아래가 원점이라 셰이더가 `uCanvasH` 로 뒤집어서 D3D 판과 같은 좌표로 계산
- `live_scene.*`: `main.cpp` 렌더 루프의 플랫폼과 무관한 부분 (상태 → HoleController → 다시 굽기(워커 스레드) → 효과 → 그리기). 첫 그림도 워커에서 굽고(GL 스레드는 기다리지 않음), 굽기는 취소할 수 있음. 마지막으로 구운 그림 한 장과 원반 무늬는 프로세스에 남겨 두어 같은 크기 장면을 다시 만들 때 굽지 않음
- `shaders/*.glsl|vert|frag` 는 빌드할 때 `gles_shaders.h` 로 들어감 (`shaders.cmake`)

리눅스에서 Python 판과 비교 (Mesa llvmpipe, 우분투 24.04):

```bash
sudo apt install cmake ninja-build g++ libegl-dev libgles-dev libegl-mesa0
cmake -S wallpaper_cpp/linux -B build_linux -G Ninja && cmake --build build_linux
python3 wallpaper_cpp/tests/compare_python.py --exe build_linux/blackhole_gles_snapshot --out /tmp/bh_cmp
python3 wallpaper_cpp/tests/compare_effects.py --exe build_linux/blackhole_gles_snapshot --out /tmp/bh_fx
```

픽셀 비교와 별도로, `check_parity.py`는 그림이 아니라 계산 결과(배열·빛 점 목록)를 원소마다 비교하고 허용 오차를 넘으면 실패로 끝난다. PR마다 CI(`.github/workflows/ci.yml`)가 돌린다.

```bash
python3 wallpaper_cpp/tests/check_parity.py build_linux/bh_parity_dump
```

| 조건 | D3D11 | GLES 3.0 |
|---|---|---|
| Python 85%·Kotlin 15%, contribution 39, 스트릭 105일, 864px | 57.2 dB | 57.4 dB |
| TypeScript·Rust·Shell, contribution 5, 120시간 쉼, 600px | 59.5 dB | 59.8 dB |
| Go, contribution 70, 스트릭 6일, 30시간 쉼, 1080px | 56.7 dB | 56.8 dB |
| 커밋 3개, 3.6초 뒤 | 49.9 dB | 49.9 dB |
| PR 머지, 2.4초 뒤 | 48.9 dB | 48.9 dB |
| 릴리스, 1.7초 뒤 | 45.1 dB | 45.1 dB |
| 오늘 12개, 3초 뒤 | 52.1 dB | 52.2 dB |
| 효과 모두 + 60시간 쉼 | 44.7 dB | 44.9 dB |

## 구조

```
src/
├─ main.cpp                    실행 옵션, 다시 붙기·실패 처리, 렌더 루프, 스냅숏
├─ common/log.*                파일 기록
├─ common/json.*               작은 JSON 읽기 (state.json, 깃허브 응답)
├─ net/github_client.*         깃허브 API (WinHTTP, gh 로그인 토큰)
├─ github/triggers.*           깃허브 확인·사건 감시 워커 (Windows)
├─ github/github_calc.*        언어 비중·스트릭·쉰 시간·날짜 계산, state.json 쓰기 (Windows·리눅스 공용, triggers.py 와 같음)
├─ github/contrib_languages.*  색: 최근 contribution 의 저장소 언어 점수 (리눅스 판과 같이 씀)
├─ platform/
│  ├─ desktop_host.*           WorkerW 찾기, 모니터, 가림 감지, 배경 복원 (예전 blackhole.py 에서 옮김)
│  ├─ wallpaper_window.*       그릴 창 (바탕화면 자식 / 보통 창)
│  └─ power.*                  배터리·절전 모드
├─ physics/                    render.py 의 무거운 계산 (GPU·Windows 와 무관)
│  ├─ constants.h              render.py·triggers.py 설정값
│  ├─ blackhole_model.*        빛 길 표, 원반 무늬, 픽셀마다 굽기(_build), 커 블랙홀
│  ├─ disk_noise_data.h        원반 무늬 노이즈 (gen_disk_noise.py 가 만듦)
│  └─ fft.*                    원반 무늬용 FFT
├─ gfx/
│  ├─ gpu.*                    D3D11 장치(내장 GPU 우선 → WARP), 스왑체인, Present1, 오프스크린
│  ├─ renderer.*               굽기 결과 업로드, 배경·블랙홀 그리기, 바뀐 곳 계산
│  └─ shaders/                 fullscreen / background / hole / fx(사건 효과 빛 점) / band(은하수 띠 빛 점) (HLSL)
├─ gles/                       OpenGL ES 3.0 판 (리눅스·프로필 GIF)
│  ├─ gles_renderer.*          renderer.* 를 GLES 로
│  ├─ live_scene.*             상태 → 부드럽게 → 다시 굽기 → 효과 → 그리기
│  └─ shaders/                 hlsl 을 GLSL ES 3.00 으로
└─ scene/
   ├─ github_state.h           깃허브 상태 구조체 (Windows·리눅스 공용)
   ├─ palette.*                언어 색·크기·열기·회전 (triggers.py 에서 옮김), state.json 읽기
   ├─ background.*             우주 배경 (render.py make_space_background, 언어 색 빛은 셰이더)
   ├─ state_source.*           상태 JSON 읽기 (state.json 파일·JSON 문자열)
   ├─ hole_controller.*        목표로 부드럽게 바꾸기, 다시 구울 값 정하기 (blackhole.py HoleController)
   ├─ effects.*                사건 효과 → 빛 점 목록 (effects.py HoleEffects)
   ├─ galaxy_band.*            은하수 띠: 잔디 → 멈춰 있는 띠 그림, 사건 → 띠 빛 점 (Windows 배경화면, 프로필 GIF 은하수 판)
   └─ quality.*                품질 단계
linux/                         리눅스 빌드 (blackhole_linux: GNOME 배경화면, GLES 스냅숏 도구)
tests/check_parity.py          Python 판과 배열·목록을 수치로 비교 (빛 길 표, 원반 무늬, 사건 효과, 깃허브 값 계산). CI 가 돌림
tests/parity_dump.cpp          check_parity.py 가 부르는 C++ 쪽 (리눅스 빌드의 bh_parity_dump)
tests/compare_python.py        Python 판과 픽셀 비교
tests/compare_effects.py       사건 효과를 Python 판과 픽셀 비교 (같은 난수로)
tests/compare_triggers.py      깃허브 값을 Python 판과 비교
tools/gen_disk_noise.py        원반 무늬 노이즈 헤더 만들기
```

## 남은 것

- `tests/` 의 비교 시험은 Python 판(`render.py`·`effects.py`·`triggers.py`)이 있어야 돎. exe 자체는 Python 이 필요 없음
