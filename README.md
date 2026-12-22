<div align="center">

# github_blackhole

**내 깃허브 활동으로 자라는 블랙홀**

최근에 쓴 언어들이 강착원반의 색이 되고, 최근 7일 contribution만큼 블랙홀이 커진다.<br>
깃허브 프로필 꾸미기와 PC 움직이는 배경화면 꾸미기를 한 저장소에서.

[English](README.en.md) · [내 블랙홀 만들기](#내-블랙홀-만들기-3단계) · [자세한 설명](#1-개요)

<img src="https://raw.githubusercontent.com/yoonheon051/github_blackhole/output/blackhole.webp" width="100%" alt="yoonheon051의 블랙홀">

<sub>↑ 만든 사람(yoonheon051)의 실제 블랙홀. 6시간마다 다시 그려진다.</sub>

</div>

## 특징

- **언어 색이 섞인다**: 최근 7일 동안 내가 커밋·PR·리뷰·이슈를 남긴 저장소들의 언어를 비중대로 섞는다. 평균 내서 탁해지는 대신, 언어마다 원반 둘레를 나눠 맡고 같이 돌면서 경계에서 섞인다. PC 배경화면에서는 저장소마다 S별이 자기 언어 색으로 블랙홀 둘레를 돌기 때문에, 원반은 가장 많이 쓴 언어 한 가지 색만 쓴다.
- **쉬면 다시 작아진다**: 크기는 누적이 아니라 **최근 7일** contribution 기준이다. 바쁜 주에는 커지고, 쉬면 줄어든다.
- **깃허브 활동에 반응한다** (PC 배경화면): 커밋을 푸시하면 빛이 감겨 들어 사라지고, PR 머지·릴리스면 원반 안쪽에 핫스팟 플레어가 돈다. 오래 쉬면 원반이 식어서 붉어지고, 연속으로 작업한 날이 길수록 빨리 돈다.
- **끊김 없이 도는 GIF**: 강착원반이 도는 모습이 이음매 없이 반복된다.
- **프로필과 PC가 같은 블랙홀**: 프로필 GIF와 PC 움직이는 배경화면(Windows 아이콘 뒤, 리눅스 GNOME)이 같은 기준으로 그려진다.
- **PC를 무겁게 하지 않는다**: Windows 배경화면은 C++/Direct3D 11로 내장 GPU에서 그린다. **Python 없이 exe 하나(약 800KB), CPU는 한 코어의 2~3%**.
- **설치 없이 Fork만으로**: GitHub Actions가 알아서 그리고 갱신한다. 서버도, 토큰도 필요 없다.

### 언어 조합에 따라

<table>
  <tr>
    <td align="center"><img src="docs/gallery/python_kotlin.gif" width="400"><br>Python 60% · Kotlin 40%</td>
    <td align="center"><img src="docs/gallery/ts_rust_shell.gif" width="400"><br>TypeScript 50% · Rust 25% · Shell 25%</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/gallery/go_dart.gif" width="400"><br>Go 50% · Dart 50%</td>
    <td align="center"><img src="docs/gallery/java.gif" width="400"><br>Java</td>
  </tr>
</table>

### 최근 7일 contribution에 따라

<img src="docs/gallery/sizes.png" width="100%" alt="contribution 수에 따른 크기">

### 깃허브 활동에 따라 (PC 배경화면)

<img src="docs/gallery/events.png" width="100%" alt="커밋·PR 머지·릴리스·쉼에 따른 효과">

### 잔디 1년치: 은하수 띠 (Windows 배경화면)

<img src="docs/galaxy_band.png" width="100%" alt="화면을 비스듬히 가로지르는 은하수와 블랙홀">

## 내 블랙홀 만들기 (3단계)

1. 이 저장소를 **Fork**한다. (오른쪽 위 Fork 버튼. 저장소 이름은 그대로 두는 것을 추천)
2. Fork한 저장소의 **Actions** 탭에서 워크플로를 켜고(`I understand my workflows...`), `profile blackhole` → **Run workflow**를 한 번 누른다. 1분 정도 뒤 `output` 브랜치에 내 블랙홀이 생긴다. 이후로는 6시간마다 알아서 갱신된다.
3. 내 프로필 저장소(`<아이디>/<아이디>`)의 `README.md`에 붙인다. `<아이디>`만 바꾸면 된다. 두 가지 판 중에 고른다.
   - 블랙홀만 (840×300):
     ```markdown
     <img src="https://raw.githubusercontent.com/<아이디>/github_blackhole/output/blackhole.webp" width="100%" alt="github blackhole">
     ```
   - 은하수(잔디 1년치)가 블랙홀 바로 뒤로 비스듬히 지나가는 판 (840×384). 블랙홀 렌즈에 휜 은하수가 그림자 둘레에 아인슈타인 고리로 감긴다:
     ```markdown
     <img src="https://raw.githubusercontent.com/<아이디>/github_blackhole/output/blackhole_galaxy.webp" width="100%" alt="github blackhole">
     ```
   - 움직이는 WebP라 GIF(256색)보다 원반의 빛이 매끈하다. 2배 크기(1680×600, 은하수 판 1680×768)라 화면 배율이 큰 노트북·폰에서도 선명하다. 같은 이름의 `.gif`도 올라가 있으니 WebP를 못 보여 주는 곳에서는 `.gif`를 쓴다.

끝. 비공개 저장소·비공개 contribution까지 반영하고 싶으면 [4장](#4-깃허브-프로필에-달기-깃꾸)의 토큰 설정을, PC 배경화면은 [6장](#6-설치와-실행)(리눅스는 [6.1](#61-리눅스-우분투-2404-gnome))을 보면 된다.

---

## 1. 개요

| 항목 | 내용 |
| --- | --- |
| 형태 | 깃허브 프로필 GIF, PC 움직이는 배경화면(Windows 바탕화면 아이콘 뒤, 리눅스 GNOME) |
| 모양 | NASA 블랙홀 시각화를 따라 그린 블랙홀. 빛이 블랙홀 옆을 휘어 가는 길을 실제로 계산해서, 원반 뒤쪽이 검은 원 위로 솟고 아랫면이 검은 원 아래 고리로 보인다 |
| 색 트리거 | 최근 7일 동안 내가 contribution을 남긴 저장소들의 주 언어 (여러 언어면 비중대로 섞음) |
| 크기 트리거 | 최근 7일 동안의 깃허브 contribution 수 |
| 사건 트리거 (배경화면) | 새 커밋 → 빛이 감겨 듦, PR 머지·릴리스 → 핫스팟 플레어, 쉰 시간 → 식음, 연속 작업일 → 회전 속도·블랙홀 자전, 오늘 contribution → 감겨 드는 오늘의 빛 |
| 실행 환경 | 배경화면: Windows 11, `blackhole.exe` 하나 (C++ / Direct3D 11, Python 필요 없음) / 리눅스: 우분투 24.04 GNOME (정지 배경, Hanabi로 움직이는 배경) / 프로필 GIF: GitHub Actions |
| 종료 (Windows) | `Ctrl + Alt + Q` (끄면 원래 배경화면으로 돌아감) |

## 2. 동작 방식

### 2.1 색: 깃허브 언어

- 크기와 같은 기준으로, **최근 7일 동안 내가 남긴 contribution**(커밋·PR·리뷰·이슈)을 저장소별로 센다 (GraphQL `contributionsCollection`). 팀원만 푸시한 저장소는 들어가지 않는다.
- 저장소마다 센 수를 그 저장소의 주 언어 점수로 더한다. 커밋 하나, PR 하나, 리뷰 하나, 이슈 하나가 모두 1점이다. 커밋은 잔디와 같은 규칙이라 기본 브랜치에 들어간 내 커밋만 센다.
- 7일 동안 언어를 알 수 있는 contribution이 없으면 30일로 넓혀서 본다.
- 점수 비중대로 언어들의 깃허브 공식 색을 섞는다. 색을 아는 언어 중 점수가 큰 순서로 3개까지 쓰고, 비중이 12%보다 작은 언어는 뺀다 (색이 탁해지지 않게). 비중은 색 목록에 없는 언어까지 합한 전체에 대해 잰다. 그래서 모르는 언어가 대부분이면 작은 언어 하나가 색을 다 차지하지 않고 기본색(주황)이 된다.
- 한 가지 색으로 평균 내지 않는다. 파랑과 노랑을 평균 내면 거의 흰색이 되기 때문이다. 대신 **언어마다 비중만큼 원반 둘레를 나눠 맡고, 원반과 함께 돌면서 경계에서 부드럽게 섞인다.** 빛 고리와 원반 선 양쪽 끝 빛도 각도마다 다른 언어 색을 띤다.
- 블랙홀 주변 배경 빛은 언어 색들을 빛처럼 섞은 한 가지 색으로 물든다.
- PC 배경화면(Windows·리눅스)은 원반을 최근 7일 가장 많이 쓴 언어 한 가지 색으로만 칠한다. 다른 언어는 저장소마다 블랙홀 둘레를 도는 S별 색으로 보인다(2.4). 프로필 GIF는 S별이 없어서 위처럼 비중대로 섞는다.
- 15분마다 다시 확인하고, 비중이 바뀌면 몇 초에 걸쳐 서서히 넘어간다.
- 언어를 알 수 없으면 기본색(주황)을 쓴다. 색 목록에 없는 언어는 섞을 때 뺀다.

<table>
  <tr>
    <td align="center"><img src="docs/mix_python_kotlin.png" width="360"><br>Python 60% · Kotlin 40%</td>
    <td align="center"><img src="docs/mix_ts_rust_shell.png" width="360"><br>TypeScript 50% · Rust 25% · Shell 25%</td>
  </tr>
</table>

### 2.2 크기: 최근 7일 contribution

- `gh` CLI(GraphQL)로 지금부터 7일 전까지의 contribution 수를 가져온다. 잔디 칸에 찍히는 것과 같은 기준이다 (커밋, PR, 이슈, 리뷰 등).
- 0개면 최소 크기(0.55), 70개(하루 10개 꼴)면 최대 크기(1.0)이다. 그 사이는 로그 비율로 커진다. 처음 몇 개에 크게 반응한다.

  | 7일 contribution | 0 | 1 | 3 | 7 | 15 | 30 | 70+ |
  | --- | --- | --- | --- | --- | --- | --- | --- |
  | 크기 | 0.55 | 0.60 | 0.67 | 0.74 | 0.82 | 0.90 | 1.00 |

- 15분마다 다시 확인한다. 기간이 계속 밀리므로 쉬면 블랙홀이 다시 작아진다.
- 배경화면은 `gh`에 로그인한 본인 기준이라 비공개 contribution도 센다.

### 2.3 화면

- 바탕화면 아이콘 뒤 레이어(WorkerW)에 창을 붙여서 배경화면처럼 보이게 한다. Windows 11 24H2 이후 구조에 맞춰 layered 자식 창으로 그린다.
- 모니터가 여러 대면 모니터마다 그 화면 중앙에 블랙홀을 하나씩 그린다. 크기는 각 모니터 높이에 맞춘다.
- 창을 최대화하거나 전체화면 앱이 바탕화면을 가리면 그 모니터만 그리기를 멈춘다. 모든 모니터가 가려지면 CPU 사용량은 0%다.

### 2.4 사건·열기·회전 (배경화면)

깃허브 이벤트 피드는 몇 시간씩 늦을 때가 있어서 쓰지 않는다. 대신 최근 푸시한 저장소 10개의 `pushed_at`을 1분마다 보고, 바뀐 저장소만 커밋·PR·릴리스를 다시 조회한다. 켤 때 있던 것은 기준으로만 기억하고, 그 뒤에 생긴 것만 사건으로 친다. 브랜치를 지우거나 Actions 봇이 푸시한 것은 사건으로 치지 않는다.

| 사건 | 효과 |
| --- | --- |
| 새 커밋 (내가 쓴 것, 최대 8개) | 커밋 수만큼 가스 덩어리가 원반을 따라 천천히 감겨 들며 뜨거워진다. 가장 안쪽 안정 궤도(ISCO)를 넘으면 빠르게 곤두박질치고, 중력 적색편이로 붉어지고 어두워지며 지평선 앞에서 사라진다 |
| 기본 브랜치가 아닌 곳에 푸시 | 가스 덩어리 하나 |
| PR 머지 | 원반 안쪽 가장자리에 핫스팟 하나가 약 3초에 한 바퀴씩 돈다 (약 7초) |
| 릴리스 | 더 밝은 핫스팟 둘이 반대편에서 돈다 (약 10초) |
| 새 저장소 | 가스 덩어리 6개 |

- 블랙홀 뒤로 돌아간 덩어리·핫스팟은 검은 원에 가려지고, 대신 중력렌즈로 휜 상이 위쪽 빛 고리를 따라 넘어간다. 앞쪽에 있는 동안에는 검은 원 바로 아래에 가는 두 번째 상이 생긴다.
- 핫스팟은 다가오는 쪽(왼쪽)에서 도플러 효과로 훨씬 밝고 푸르게, 멀어지는 쪽에서 어둡고 붉게 보여서 한 바퀴마다 깜빡인다. 밝을 때는 빛 고리 전체도 은은하게 밝아진다. 우리 은하 중심 블랙홀(Sgr A*)에서 관측되는 플레어를 흉내 낸 것이다.
- 제트는 넣지 않았다. 실제 블랙홀도 제트를 뿜지만, 가르강튀아는 물질이 조금씩만 떨어지는 조용한 블랙홀로 설정돼 있어서 제트가 없다. 실제 제트는 몇 초가 아니라 수년~수백만 년 동안 이어지는 현상이기도 하다.

- **열기**: 잔디 기준으로 마지막으로 활동한 날이 끝난 뒤 24시간까지는 그대로다. 그 뒤로 7일째까지 서서히 식어서 붉고 어두워진다. 새 사건이 생기면 바로 다시 뜨거워진다.
- **회전**: 오늘(또는 어제)까지 이어진 연속 작업일만큼 빨라진다. 14일 이상이면 기본 속도의 1.6배다. 속도는 몇 초에 걸쳐 부드럽게 바뀐다.
- **자전**: 연속 작업일이 길수록 블랙홀 자체도 빨리 자전한다(14일 이상이면 자전 빠르기 0.75). 자전하는 블랙홀(커 블랙홀)은 원반이 다가오는 쪽(왼쪽)으로 도는 빛이 더 가까이 붙을 수 있어서, 그림자가 그쪽이 납작해지고 오른쪽으로 치우친다. 원반 안쪽 끝도 블랙홀에 더 가까이 붙는다. 그림자 양 끝 위치는 실제 커 블랙홀 값에 맞췄고, 모양은 흉내 낸 것이다.
- **S별**: 최근 7일 동안 contribution을 남긴 저장소가 하나씩 별이 되어 블랙홀 둘레를 길쭉한 타원 궤도로 돈다(많은 순으로 최대 8개). 우리 은하 중심 블랙홀 둘레를 도는 S2 같은 별들을 따라 한 것이다. 별 색은 그 저장소 주 언어 색, 크기와 밝기는 그 저장소 활동량이고, 궤도 모양은 저장소 이름으로 정해져서 켤 때마다 같다. 케플러 법칙대로 블랙홀에 가까울 때 빨라지고 멀 때 느려진다. 블랙홀 뒤를 지날 때는 중력렌즈로 바깥쪽에 밝아진 상과 반대편에 흐린 상이 생기고, 그림자 안쪽은 가려진다. 한 바퀴는 실제로는 십수 년이지만 여기서는 30초~1분 남짓이다. 오래 쉬면 원반처럼 어두워진다.
- **소행성대**: 내 저장소들에 남아 있는 작업 브랜치 하나가 돌 하나가 되어, 원반보다 기울어진 고리를 이루고 천천히 돈다(최대 120개). 저장소마다 기본 브랜치 하나와 자동으로 만들어지는 `output`·`gh-pages`는 빼고, Fork하거나 보관한 저장소는 세지 않는다. 브랜치를 만들면 돌이 늘고, 지우면 돌 하나가 원반으로 감겨 들어 달아오르다 반짝 하고 사라진다. 아직 정리하지 않은 작업이 블랙홀 둘레에 떠 있는 셈이다. 1분마다 확인한다. S별과 소행성대는 Windows 배경화면에만 있다.
- **오늘의 빛**: 오늘 contribution 수만큼(최대 24개) 작은 빛 조각이 원반 바깥에서 1분 남짓 걸려 천천히 감겨 들어온다. 안쪽 끝에 닿으면 사라졌다가 다시 바깥에서 나타난다. 하루 활동량이 원반 위에 쌓여 보인다.
- **별빛 휘기**: 블랙홀 뒤쪽 별빛도 중력렌즈로 휜다. 그림자 근처의 별은 늘어나 짧은 호가 되고, 그림자 둘레에 별빛 고리(아인슈타인 링)가 생긴다. 원반과 같은 빛 길 계산을 쓴다.
- 사건을 찾으면 45초 뒤에 크기·색·스트릭도 다시 확인한다. contribution 집계가 조금 늦게 반영되기 때문이다.

### 2.5 은하수 띠 (Windows 배경화면)

잔디 1년치를 실제 은하수처럼 화면 왼쪽 아래에서 오른쪽 위로 비스듬히 깐다. 블랙홀 바로 뒤를 지나가서, 블랙홀 렌즈에 휜 은하수가 그림자 둘레에 아인슈타인 고리로 감기고 고리 안쪽에는 뒤집힌 상이 보인다 (프로필 은하수 판과 같은 계산. `--no-einstein`이면 예전처럼 비켜 지나감). 하루가 한 자리다. 블랙홀을 사이에 두고 왼쪽 아래 끝부터 블랙홀까지가 앞 6개월, 블랙홀부터 오른쪽 위 끝까지가 최근 6개월이다(블랙홀 뒤에 가려지는 날이 없게). 잔디처럼 띠 두께 방향은 요일 순서라 위쪽이 일요일, 아래쪽이 토요일이다. 깃허브 잔디와 같은 단계로, 안 한 날은 빛이 빠진 흑점, 1단계는 은하수 빛과 같은 색의 옅은 먼지구름(이어진 날끼리 모여 바탕 빛이 됨), 2~4단계는 별이 되어 진할수록 밝은 별부터 성단까지 밝아진다. 은하수 빛은 미리 깔지 않고 2단계 이상인 날 자리에만 번진다(2단계 아주 옅게, 3단계 약하게, 4단계 강하게). 그래서 활동이 이어진 때만 은하수가 밝게 이어지고, 바빴던 때일수록 빛이 따뜻하다. 우리 은하 중심에 블랙홀이 있듯이 블랙홀 뒤에도 옅은 언어 색 중심부 빛이 깔려서, 렌즈에 휘어 블랙홀 둘레에 가는 빛 고리로 감긴다(원반 둘레가 뿌옇게 덮이지 않게 옅고 좁게). 바쁜 주에는 붉은 수소 구름과 언어 색 성운이 낀다. `--flat-band`를 주면 예전처럼 작업표시줄 바로 위 얇은 띠로 그린다(별자리 선 포함). 오래 쉬면 원반처럼 별도 식어서 붉고 어두워진다.

사건도 띠에 같이 나타난다. 커밋은 오늘 별로 떨어지는 유성우, PR 머지는 오늘 별에서 터지는 초신성과 피어나는 성운, 릴리스는 띠를 가로지르는 혜성, 새 저장소는 고리를 두른 행성이 된다. 사건이 없을 때도 잔디 별이 가끔 십자 빛을 내며 반짝이고(진한 날일수록 자주·밝게), 오늘 별은 천천히 숨 쉬듯 밝아졌다 어두워진다. 멈춰 있는 부분은 깃허브 값이 바뀔 때만 한 번 그려 두고, 움직이는 게 없으면 띠를 다시 그리지 않아서 평소에 더하는 부하가 거의 없다. 자세한 내용은 [wallpaper_cpp/README.md](wallpaper_cpp/README.md#은하수-띠-8단계)에 있다.

### 2.6 물리: 어떻게 계산했고, 현실과 어디가 다른가

그림은 "실제 물리로 계산한 뼈대" 위에 "보기 좋게 만든 살"을 얹은 것이다. 코드는 `wallpaper_cpp/src/physics/blackhole_model.cpp`에 있고, Windows·리눅스·프로필이 같이 쓴다. 길이는 모두 슈바르츠실트 반지름(rs, 사건의 지평선 반지름) 단위다.

#### 계산으로 나오는 부분

| 무엇 | 어떻게 |
| --- | --- |
| 빛이 휘는 길 | 자전하지 않는 블랙홀(슈바르츠실트) 둘레의 빛 궤도 방정식 `u'' = -u + 1.5u²`(u = rs/r)를 RK4로 푼다. 충격 변수 b(빛이 블랙홀 중심을 비껴가는 거리) 약 2,350개(0.01~300 rs)에 대해 한 번만 풀어 표로 두고, 빛이 얼마나 꺾여 나가는지(`defl`)와 원반 면을 몇 번째로 지나는지를 저장한다. 블랙홀에 빨려 드는 빛은 검게 남는다 |
| 원반의 세 겹 상 | 원반은 7° 위에서 내려다본다(`DISK_INCL_DEG`). 화면의 각 점에서 출발한 빛이 원반 면을 처음 지나는 곳(k=0, 바로 보이는 원반), 블랙홀을 반 바퀴 돌고 지나는 곳(k=1, 그림자 위로 솟은 뒤쪽 원반과 아래 고리), 한 바퀴 더 돈 곳(k=2, 그림자 바로 바깥의 가는 고리)을 찾는다. 원반은 불투명해서 앞의 상이 뒤의 상을 가린다. "원반 뒤쪽이 그림자 위로 솟는" 모양은 이 계산에서 나온다 |
| 그림자 크기 | 그림자 반지름은 빛이 블랙홀 둘레를 도는 한계 b = 1.5·√3 ≈ 2.598 rs(`B_CRIT`)다. 실제 이론값 그대로이고, 이 반지름을 화면의 `HORIZON`(창 반지름의 0.24배 × 크기) 크기로 그린다 |
| 원반 회전 속도 | 안쪽 끝에서 `SPIN_SPEED`(0.9 rad/s)로 돌고, 바깥으로 갈수록 반지름의 1.5제곱에 반비례해 느려진다(케플러 회전, ω ∝ r^-1.5). 그래서 무늬가 안쪽부터 감겨 늘어난다 |
| 자전할 때 원반 안쪽 끝 | 자전 빠르기 a에 따른 가장 안쪽 안정 궤도(ISCO)를 바딘 공식 그대로 계산한다(a=0이면 6 M = 3 rs, a=0.75면 약 3.16 M) |
| 자전할 때 그림자 양 끝 | 커 블랙홀 적도면에서 빛이 도는 궤도의 순행·역행 한계 b를 정확한 식으로 구해서, 그림자 왼쪽(다가오는 쪽)·오른쪽 끝을 그 값에 맞춘다 |
| 별빛 휘기·아인슈타인 고리 | 같은 빛 길 표의 꺾임각 α(b)로, 화면의 b 자리에 보이는 별빛이 원래 어디 있던 것인지 구한다: 원래 자리 = b − D·α(b). D는 관측자까지의 거리로 `LENS_A`(9 rs)다. b = D·α가 되는 b ≈ 5.12 rs(그림자 반지름의 약 1.97배)에 블랙홀 바로 뒤의 빛이 고리로 퍼지고, 그 안쪽에는 반대편 하늘이 뒤집혀 보인다. 은하수 띠가 블랙홀 바로 뒤를 지나게 깔아서 고리가 은하수 빛으로 생긴다 |
| 원반 빛이 그림자 둘레를 넘어가는 모습 | 사건 효과의 가스 덩어리·핫스팟도 같은 표로 k=0·1·2 위치를 찾아 그린다. 뒤로 돌아간 덩어리는 그림자 위 고리를 따라 보인다 |

#### 현실과 다른 부분

| 무엇 | 이 그림 | 실제 |
| --- | --- | --- |
| 도플러 밝기 | 다가오는 쪽(왼쪽)이 12% 더 밝다(`DOPPLER`). 색은 그대로다 | 안쪽 원반은 빛의 절반 가까운 속도로 돈다. 다가오는 쪽은 수 배~수십 배 밝고 푸르며, 멀어지는 쪽은 거의 안 보일 만큼 어둡고 붉다. 영화 「인터스텔라」도 보기 좋게 이 효과를 뺐다. 사건 효과의 핫스팟만 이 쪽에 조금 더 가깝게 깜빡인다 |
| 중력 적색편이 | 원반에는 없다. 감겨 드는 가스 덩어리만 ISCO 안쪽에서 붉어지고 어두워지게 흉내 냈다 | 안쪽 원반일수록 빛이 붉어지고 어두워진다 |
| 원반 색 | 깃허브 언어 색. 언어마다 원반 둘레를 나눠 맡는다 | 온도에 따른 흑체 색. 별 질량 블랙홀이면 X선, 거대 블랙홀이면 자외선이 대부분이라 눈으로 보면 푸르스름한 흰색이다 |
| 원반 밝기 분포 | 반지름의 0.4제곱에 반비례(`(r_in/r)^0.4`)해서 바깥까지 꽤 밝다 | 얇은 원반 이론(노비코프-손)에서는 대략 r^-3으로 떨어지고 안쪽 끝에서 0이 된다. 실제로는 안쪽만 밝은 좁은 고리에 가깝다 |
| 원반 안쪽 끝 | 자전하지 않을 때 2.3 rs(`R_IN`). 자전하면 2.3 × (ISCO/6)^0.6으로, 줄어드는 비율을 일부러 누그러뜨렸다 | 자전하지 않으면 ISCO인 3 rs보다 안쪽에는 원반이 없다. 이 그림은 원반을 0.7 rs 더 안쪽까지 그린다 |
| 원반 무늬 | 미리 만들어 둔 잡음 무늬(`physics/disk_noise_data.h`)를 케플러 속도로 돌리고, 두 장을 9초 주기로 번갈아 섞어 무늬가 끝없이 감기지 않게 했다 | 자기장과 난류로 뭉치고 흩어지는 가스. 시뮬레이션하려면 슈퍼컴퓨터가 필요하다 |
| 원반 두께 | 두께 0인 면 | 얇아도 두께가 있고, 안쪽은 부풀어 오른다 |
| 자전하는 블랙홀 | 빛 길은 자전하지 않는 블랙홀로 계산하고, 그림자 양 끝만 커 블랙홀 값에 맞게 좌표를 늘이고 줄여서 흉내 낸다 | 빛 길 자체가 비틀리고(끌림 효과), 원반 상 모양도 좌우가 다르게 일그러진다 |
| 관측자 거리 | 원반·그림자는 관측자가 무한히 먼 곳에 있다고 보고 계산한다. 뒤쪽 별빛 휘기만 관측자를 9 rs 거리에 둔다 | 한 관측자가 둘을 다 본다. 관측자가 무한히 멀면 아인슈타인 고리도 그림자에서 한없이 멀어져 화면 밖으로 나간다. 반대로 관측자가 정말 9 rs에 있으면 원반이 원근 때문에 훨씬 크고 다르게 일그러져 보인다. 고리를 그림자 둘레에 보이게 하려고 둘을 나눴다 |
| 별빛 휘기 계산 | 작은 각 근사(원래 자리 = b − D·α)라서, 9 rs처럼 가까운 거리에서는 정확하지 않다. 그림자 바로 바깥의 여러 번 감긴 별빛 상도 넣지 않았다 | 정확히 하려면 별빛도 원반처럼 빛 길을 끝까지 따라가야 한다 |
| 빛 고리(광자 고리) | 그림자 가장자리 b ≈ 1.004·b_crit에 가우스 모양의 밝은 선과 둘레의 은은한 빛을 손으로 넣었다 | 실제 광자 고리는 원반 빛이 여러 번 감겨 생기는 아주 가는 선의 겹이다(k=2 이후). 이 그림은 k=2까지만 계산하고 나머지는 이 선으로 대신한다 |
| 밝기 대비 | 원반·별·은하수가 한 화면에 같이 잘 보인다. 블랙홀 둘레의 언어 색 번짐도 보기 좋게 넣은 것이다 | 원반이 은하수보다 엄청나게 밝아서, 원반이 제대로 찍히게 노출을 맞추면 별과 은하수는 보이지 않는다 |
| 식음·회전 속도·크기 | 쉰 시간·스트릭·contribution 수에 따라 색·속도·크기를 바꾼다 | 깃허브 활동에 맞춘 연출이다. 실제 블랙홀의 크기는 질량으로 정해지고, 원반 회전 속도는 크기로 정해진다 |
| 은하수 띠 | 하루 = 한 자리 (안 한 날 흑점, 1단계 먼지구름, 2~4단계 별). 은하수 빛은 2단계 이상인 날에만 번짐, 바쁜 주에 붉은 수소 구름이 낀다. 모양은 은하수를 따라 했지만 배치는 잔디 데이터다 | 은하 중심부와 성운의 위치는 실제 천체 분포를 따른다 |

## 3. 언어별 색상

> 예전에 찍어 둔 미리보기 그림이다 (지금 판과 눈으로 구별되지 않을 만큼 같다). 다시 찍으려면 리눅스 빌드의 스냅숏 프로그램을 쓴다 (`./build_linux/blackhole_gles_snapshot --lang Kotlin --snapshot a.bmp`).
> 색은 깃허브 linguist 색을 가장 밝은 채널이 1이 되도록 밝혀서 쓴다.

<table>
  <tr>
    <td align="center"><img src="docs/colors/default.png" width="240"><br><b>기본</b><br><code>주황</code></td>
    <td align="center"><img src="docs/colors/python.png" width="240"><br><b>Python</b><br><code>#3572A5</code></td>
    <td align="center"><img src="docs/colors/kotlin.png" width="240"><br><b>Kotlin</b><br><code>#A97BFF</code></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/colors/java.png" width="240"><br><b>Java</b><br><code>#b07219</code></td>
    <td align="center"><img src="docs/colors/javascript.png" width="240"><br><b>JavaScript</b><br><code>#f1e05a</code></td>
    <td align="center"><img src="docs/colors/typescript.png" width="240"><br><b>TypeScript</b><br><code>#3178c6</code></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/colors/dart.png" width="240"><br><b>Dart</b><br><code>#00B4AB</code></td>
    <td align="center"><img src="docs/colors/html.png" width="240"><br><b>HTML</b><br><code>#e34c26</code></td>
    <td align="center"><img src="docs/colors/css.png" width="240"><br><b>CSS</b><br><code>#663399</code></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/colors/c.png" width="240"><br><b>C</b><br><code>#555555</code></td>
    <td align="center"><img src="docs/colors/cpp.png" width="240"><br><b>C++</b><br><code>#f34b7d</code></td>
    <td align="center"><img src="docs/colors/csharp.png" width="240"><br><b>C#</b><br><code>#7355dd</code></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/colors/go.png" width="240"><br><b>Go</b><br><code>#00ADD8</code></td>
    <td align="center"><img src="docs/colors/rust.png" width="240"><br><b>Rust</b><br><code>#dea584</code></td>
    <td align="center"><img src="docs/colors/swift.png" width="240"><br><b>Swift</b><br><code>#F05138</code></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/colors/shell.png" width="240"><br><b>Shell</b><br><code>#89e051</code></td>
    <td align="center"><img src="docs/colors/jupyter_notebook.png" width="240"><br><b>Jupyter Notebook</b><br><code>#DA5B0B</code></td>
    <td align="center"><img src="docs/colors/vue.png" width="240"><br><b>Vue</b><br><code>#41b883</code></td>
  </tr>
</table>

표에 없는 언어 중 색 표(`wallpaper_cpp/src/scene/palette.cpp`)에 있는 것(PowerShell, Ruby, PHP, Svelte, Lua, R, Scala, Objective-C, Batchfile)도 같은 방식으로 색이 정해진다. 목록에 없는 언어는 기본색을 쓴다.

## 4. 깃허브 프로필에 달기 (깃꾸)

GitHub Actions가 6시간마다 블랙홀 GIF를 두 가지 판으로 새로 만들어 이 저장소의 `output` 브랜치에 올린다. 블랙홀만 있는 `blackhole.gif`(840×300, 약 1~1.5MB)와, 은하수가 블랙홀 바로 뒤로 비스듬히 지나가는 `blackhole_galaxy.gif`(840×384)다. 은하수 띠는 배경화면의 것([2.5](#25-은하수-띠-windows-배경화면))과 같고, 블랙홀 렌즈를 그림 전체에 입혀서 은하수가 그림자 둘레에 아인슈타인 고리로 감기고 고리 안쪽에는 뒤집힌 상이 보인다 (관찰자가 블랙홀에서 슈바르츠실트 반지름의 9배 거리에 있다고 보고, 빛이 꺾인 각은 빛 궤도 방정식을 푼 값). `--no-einstein`을 주면 예전처럼 렌즈는 블랙홀 둘레에만 걸고 띠는 블랙홀을 비켜 지나간다. 잔디 1년치가 별로 깔리고, 블랙홀 중심이 그림 한가운데에 온다. 띠는 멈춰 있다(배경화면의 사건 효과는 넣지 않는다). 깃허브 조회가 하나라도 실패하면 그 회차는 실패로 끝나고 아무것도 올리지 않는다 (기본색 그림으로 덮지 않고 지난번 결과가 그대로 남음).
색과 크기 기준은 배경화면과 같다. 강착원반이 도는 모습이 끊김 없이 반복된다.
아이디는 저장소 주인으로 자동으로 정해지므로 Fork하면 그대로 내 블랙홀이 된다.

1. 이 저장소 **Actions** 탭에서 `profile blackhole` 워크플로를 한 번 수동 실행(Run workflow)한다. 이후로는 자동으로 돈다. (Fork한 저장소는 Actions를 먼저 켜야 한다)
2. 프로필 저장소(`<아이디>/<아이디>`)의 `README.md`에 아래를 붙인다. 은하수 띠 판을 쓰려면 `blackhole.webp`를 `blackhole_galaxy.webp`로 바꾼다. (각각 같은 이름의 `.gif`도 있다. WebP가 더 매끈하고 작다)
   ```markdown
   <p align="center">
     <img src="https://raw.githubusercontent.com/<아이디>/github_blackhole/output/blackhole.webp" width="100%" alt="github blackhole">
   </p>
   ```
3. (선택) 비공개 저장소·비공개 contribution까지 반영하려면 PAT를 만들어 이 저장소 **Settings → Secrets and variables → Actions**에 `BLACKHOLE_TOKEN`으로 넣는다.
   - classic PAT: `repo`, `read:user` 권한
   - 없으면 기본 토큰으로 공개 저장소·공개 contribution만 본다.

로컬에서 미리 보기 (리눅스. 깃허브 조회·그리기·GIF/WebP 저장을 C++ 프로그램 `blackhole_profile` 하나가 한다. 준비물은 [6.1](#61-리눅스-우분투-2404-gnome)에 `libwebp-dev`를 더한 것):

```bash
sudo apt install libwebp-dev
cmake -S wallpaper_cpp/linux -B build_linux -G Ninja && cmake --build build_linux --target blackhole_profile
build_linux/blackhole_profile --lang Python:3,Kotlin:2 --contrib 40 --out dist/blackhole.gif
build_linux/blackhole_profile --out dist/blackhole.gif --galaxy-out dist/blackhole_galaxy.gif   # 두 판을 한 번에 (gh 로그인 필요)
```

조회·그리기·인코딩 중 하나라도 실패하면 아무 파일도 쓰지 않고 실패(코드 1)로 끝난다. Actions 는 이때 올리지 않으므로 지난번 그림이 남는다.

| 옵션 | 기본값 | 설명 |
| --- | --- | --- |
| `--login <아이디>` | - | 이 사용자의 공개 정보로 계산. 없으면 `gh` 로그인한 본인 |
| `--lang`, `--contrib` | - | 깃허브 조회 대신 값을 직접 지정. 언어는 `Kotlin` 또는 `Python:3,Kotlin:2`처럼 비중과 함께 |
| `--out`, `--galaxy-out` | `dist/blackhole.gif`, - | 블랙홀만 / 은하수 띠 판 GIF 경로. 같은 이름의 `.webp`도 저장 |
| `--width`, `--height` | 840, 300 | GIF 크기 (WebP 는 `--webp-scale` 배) |
| `--fps`, `--seconds` | 12, 5 | 프레임 수, 반복 길이 |
| `--band-height` | 84 | 은하수 띠 높이 (GIF 기준 px) |
| `--no-einstein` | - | 은하수 판에서 아인슈타인 고리 끄기 (띠가 블랙홀을 비켜 지나감) |
| `--webp-scale` | 2 | 2: 2배로 그려 WebP 는 그대로, GIF 는 반으로 줄임. 1: 둘 다 같은 크기 |

GIF 옆에 `status.json`(언어별 비중, 7일 contribution, 크기, 스트릭, 쉰 시간, 오늘 contribution, 갱신 시각)도 같이 올라간다. 리눅스 배경화면이 `gh` 없이 돌 때 이 값을 쓴다.

## 5. 파일 구성

| 파일 | 역할 |
| --- | --- |
| `wallpaper_cpp/` | Windows 움직이는 배경화면 (C++ / Direct3D 11). 자세한 내용은 [wallpaper_cpp/README.md](wallpaper_cpp/README.md) |
| `wallpaper_cpp/linux/` | 리눅스(GNOME) 배경화면 `blackhole_linux`(정지 배경 또는 Hanabi용 반복 영상)와 프로필 이미지 프로그램 `blackhole_profile` (깃허브 조회 + 그리기 + GIF·WebP·`status.json` 저장, C++ / OpenGL ES) |
| `.github/workflows/profile.yml` | 6시간마다 `blackhole_profile`을 빌드해 프로필 GIF·WebP를 다시 만들고 `output` 브랜치에 올림 (빌드나 조회가 실패하면 그 회차는 올리지 않음) |
| `.github/workflows/wallpaper_exe.yml` | `wallpaper_cpp/`가 바뀌면 `blackhole.exe`를 빌드해 [`wallpaper` 릴리스](../../releases/tag/wallpaper)에 올림 |
| `.github/workflows/ci.yml` | PR마다 리눅스·Windows 빌드, 셰이더 설정값 시험, 화질 단계 시험, 깃허브 조회, 스냅숏·짧은 영상·프로필 이미지 |
| `docs/` | README 이미지 |

## 6. 설치와 실행

Windows 배경화면은 C++ / Direct3D 11로 만든 `blackhole.exe` 하나로 돈다. Python도, Visual Studio도 필요 없다.

1. [`wallpaper` 릴리스](../../releases/tag/wallpaper)에서 `blackhole.exe`를 받는다. (Fork했다면 내 저장소의 Actions 탭에서 `wallpaper exe` → **Run workflow**를 한 번 누르면 내 릴리스에도 생긴다)
2. 깃허브 CLI에 로그인한다. 비공개 저장소와 비공개 contribution도 계산에 들어간다. 로그인하지 않으면 지난번 값으로 고정해서 돈다.
   ```powershell
   gh auth login
   ```
3. `blackhole.exe`를 실행한다. 끄려면 `Ctrl + Alt + Q`.
4. 부팅할 때 자동으로 켜려면 받은 exe를 `wallpaper_cpp\bin\`에 두고 아래를 실행한다. (`-Off`로 끔)
   ```powershell
   .\wallpaper_cpp\tools\set_startup.ps1
   ```
   이렇게 설치한 exe는 릴리스에 새 `blackhole.exe`가 올라오면 스스로 받아서 바꾸고 다시 켠다 (6시간마다 확인, 받은 파일의 SHA-256을 확인한 뒤에만).

직접 빌드하려면 Visual Studio 2022의 "C++를 사용한 데스크톱 개발"을 설치하고 [wallpaper_cpp/README.md](wallpaper_cpp/README.md#빌드)를 따른다.

### 테스트용 옵션

트리거 값을 직접 지정해서 색과 크기를 미리 볼 수 있다.

```powershell
.\blackhole.exe --window --lang Python:3,Kotlin:2 --contrib 40
```

| 옵션 | 설명 |
| --- | --- |
| `--window` | 바탕화면 대신 보통 창에 그린다 |
| `--lang <언어>` | 깃허브 대신 지정한 언어 색을 쓴다. `Python:3,Kotlin:2`처럼 여러 개를 비중과 함께 줄 수 있다 |
| `--contrib <수>` | 깃허브 대신 지정한 7일 contribution 수로 크기를 정한다 |
| `--demo` | 깃허브 대신 몇 초마다 가짜 커밋·머지·릴리스를 일으켜 효과를 보여 준다 |
| `--streak <일>` | 연속 작업일을 직접 지정해서 회전 속도와 자전을 본다 (`--streak 14`면 가장 빠름) |
| `--today <개>` | 오늘 contribution 수를 직접 지정해서 오늘의 빛을 본다 |
| `--idle <시간>` | 마지막 활동 뒤 지난 시간을 직접 지정해서 식은 모습을 본다 (`--idle 168`이면 다 식음) |
| `--fps <수>` | 초당 프레임 (기본 30) |
| `--seconds <초>` | 그 시간 뒤 스스로 끝낸다 (부하 측정용) |

나머지 옵션(`--offline`, `--force-warp`, `--snapshot` 등)은 [wallpaper_cpp/README.md](wallpaper_cpp/README.md#실행)에 있다.

### 6.1 리눅스 (우분투 24.04 GNOME)

GNOME(Wayland)에서는 프로그램이 바탕화면 아이콘 뒤에 창을 붙일 수 없어서 Windows 판 방식은 쓸 수 없다. 대신 `wallpaper_cpp/linux`의 `blackhole_linux`(C++)가 두 가지 방식을 제공한다. 그리기는 프로필 GIF와 같은 OpenGL ES 렌더러를 화면 없이(EGL) 돌린다. GPU가 있으면 GPU를 쓰고, 없으면 Mesa가 CPU로 그린다. Python은 필요 없다.

| 방식 | 명령 | 동작 |
| --- | --- | --- |
| 정지 배경 | `./build_linux/blackhole_linux` | 모니터 해상도에 맞춰 한 장을 그려 GNOME 배경화면으로 지정한다. 그릴 때마다 원반이 조금씩 돌아간 모습이 된다 |
| 움직이는 배경 | `./build_linux/blackhole_linux --video` | 이음매 없이 반복되는 12초 영상(WebM, VP9)을 만들어 [Hanabi](https://github.com/jeffshee/gnome-ext-hanabi) 확장의 영상으로 지정한다 |

`--loop`를 붙이면 15분마다 깃허브 값을 다시 확인한다. `--video --loop`는 값(언어·크기·스트릭·식음)이 바뀌었을 때만 영상을 다시 만든다 (1080p 기준 GPU 없이 4코어에서 약 22초).

**깃허브 값**: `gh`에 로그인돼 있으면 Windows 판처럼 직접 조회한다 (비공개 contribution, 스트릭, 쉰 시간 포함). `gh`가 없으면 Actions가 만든 `output` 브랜치의 `status.json`을 받아 쓴다 (언어, 7일 contribution, 스트릭, 쉰 시간, 오늘 contribution). 다 받으면 `~/.local/share/github_blackhole/values.json`에 저장해 두고, 다음에 조회가 실패하면 받지 못한 값만 그 값으로 채운다 (쉰 시간은 저장한 뒤로 지난 만큼 더함). 저장한 값도 없으면 기본값으로 그린다. 아이디는 저장소 주인으로 정해진다 (`--login`으로 바꿀 수 있음).

**1. 준비와 빌드** (ffmpeg 없이 GStreamer로 인코딩한다. 우분투 데스크톱에는 GStreamer가 대부분 이미 깔려 있다)

```bash
sudo apt install cmake ninja-build g++ libegl-dev libgles-dev libegl-mesa0 libcurl4-openssl-dev zlib1g-dev \
                 gstreamer1.0-tools gstreamer1.0-plugins-good libgtk-4-media-gstreamer
git clone https://github.com/<아이디>/github_blackhole ~/github_blackhole
cd ~/github_blackhole
cmake -S wallpaper_cpp/linux -B build_linux -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build_linux
./build_linux/blackhole_linux          # 정지 배경만 쓸 거면 여기서 끝
```

**2. Hanabi 설치** (움직이는 배경). Hanabi 최신판은 GNOME 50용이라 GNOME 46용 브랜치를 쓴다. meson이 있으면 `./run.sh install`, 없으면 아래처럼 직접 복사한다.

```bash
git clone -b gnome-46 https://github.com/jeffshee/gnome-ext-hanabi /tmp/hanabi && cd /tmp/hanabi
U=hanabi-extension@jeffshee.github.io; E=~/.local/share/gnome-shell/extensions/$U
mkdir -p $E/renderer $E/schemas
cp src/*.js LICENSE src/assets/hanabi-symbolic.svg $E/
cp src/renderer/renderer.js src/renderer/stylesheet.css $E/renderer/ && chmod +x $E/renderer/renderer.js
sed -e "s/@uuid@/$U/g" -e "s/@settings_schema@/io.github.jeffshee.hanabi-extension/" -e "s/@version@/1/" \
    src/metadata.json.in > $E/metadata.json
cp src/schemas/*.gschema.xml $E/schemas/ && glib-compile-schemas $E/schemas
```

**3. 영상 만들고 켜기**

```bash
cd ~/github_blackhole
./build_linux/blackhole_linux --video             # 영상을 만들어 Hanabi에 지정 + 같은 모습의 정지 배경
gnome-extensions enable hanabi-extension@jeffshee.github.io
```

Wayland에서는 새로 설치한 확장이 GNOME Shell을 다시 시작해야 보인다. `does not exist`가 나오면 로그아웃했다가 다시 로그인한 뒤 위 `enable`을 다시 실행한다.

**4. 자동 갱신** (로그인할 때 켜지고 15분마다 확인)

```bash
mkdir -p ~/.config/systemd/user && cat > ~/.config/systemd/user/github-blackhole.service <<'EOF'
[Unit]
Description=GitHub blackhole wallpaper
After=graphical-session.target
PartOf=graphical-session.target

[Service]
ExecStart=%h/github_blackhole/build_linux/blackhole_linux --video --loop
Restart=on-failure
RestartSec=60

[Install]
WantedBy=graphical-session.target
EOF
systemctl --user daemon-reload && systemctl --user enable --now github-blackhole.service
```

정지 배경만 쓸 거면 `--video`를 뺀다.

**끄기**: `gnome-extensions disable hanabi-extension@jeffshee.github.io` 후 `./build_linux/blackhole_linux --restore` (처음 실행할 때 저장해 둔 원래 배경화면으로 돌아감). 자동 갱신도 끄려면 `systemctl --user disable --now github-blackhole.service`.

| 옵션 | 설명 |
| --- | --- |
| `--video` | 움직이는 배경: Hanabi용 반복 영상을 만들어 지정 |
| `--loop` | 15분마다 다시 확인 |
| `--restore` | 원래 배경화면으로 되돌림 |
| `--login <아이디>` | `gh`가 없을 때 `status.json`을 받을 아이디 |
| `--size 2560x1440` | 그림 크기. 기본은 가장 큰 모니터 해상도 |
| `--lang`, `--contrib`, `--streak`, `--idle`, `--today` | 값을 직접 지정해서 미리 보기 (Windows 판과 같음) |
| `--out a.png` / `--out a.webm` | 파일만 만들고 배경화면은 바꾸지 않음 |
| `--fps`, `--seconds`, `--bitrate` | 영상의 초당 프레임, 길이, 비트레이트 |

리눅스 판의 한계:

- 미리 만든 12초 영상이 반복되는 방식이라 새 커밋·PR 머지·릴리스 효과와 오늘의 빛은 없다. 색·크기·자전·식음만 반영된다.
- 모니터가 여러 대여도 블랙홀 하나를 모든 화면에 같은 그림으로 채운다.
- 영상 재생은 Hanabi가 한다. 하드웨어 디코딩(VA-API)이 없으면 CPU를 조금 쓰고, 창을 최대화하거나 전체화면이면 Hanabi가 재생을 멈춘다.
- 만든 그림과 영상은 `~/.local/share/github_blackhole/`에 저장되고, 예전 것은 지워진다.

예전에 있던 Python 판(`blackhole_linux.py`)은 없앴다. 쓰던 사람은 위처럼 빌드한 뒤 systemd 서비스의 `ExecStart`만 바꾸면 된다. 옵션, 저장 위치(`~/.local/share/github_blackhole/`), 원래 배경화면 백업이 같아서 그대로 이어진다.

## 7. 설정값

`wallpaper_cpp/src/physics/constants.h`: 모양과 깃허브 값 설정. 셰이더(`hole.hlsl`, `hole.frag`)에도 같은 이름으로 적힌 값은 같이 고친다 (같은지 CI가 `wallpaper_cpp/tests/shader_constants_test.cpp`로 확인한다). 화면 대비 크기(`kSizeRatio`)는 `wallpaper_cpp/src/main.cpp`, 초당 프레임은 `--fps`로 정한다

| 이름 | 기본값 | 설명 |
| --- | --- | --- |
| `kSizeRatio` (C++) | 0.8 | 화면 높이 대비 블랙홀 최대 크기 |
| `SPIN_SPEED` | 0.9 | 원반 회전 속도 |
| `DISK_INCL_DEG` | 7 | 원반 면을 올려다보는 각도. 클수록 앞쪽 원반 띠가 두껍고 위로 솟은 부분이 낮아진다 |
| `ROLL_DEG` | 0 | 원반 선이 기울어진 각도. 0이면 수평 |
| `HORIZON` | 0.24 | 그림자(검은 원) 크기 |
| `R_IN` | 2.3 | 원반 안쪽 끝 (슈바르츠실트 반지름 단위) |
| `DISK_GAIN`, `GLOW` | 1.35, 0.06 | 원반 밝기, 원반 둘레 번짐 세기 |
| `DOPPLER` | 0.12 | 다가오는 쪽(왼쪽)이 더 밝은 정도 |
| `LENS_A` | 9.0 | 뒤쪽 별빛을 휠 때 쓰는 관측자 거리 (rs). 클수록 별빛이 많이 휘고 아인슈타인 고리가 커진다 ([2.6](#26-물리-어떻게-계산했고-현실과-어디가-다른가)) |
| `SPIN_A_MAX` | 0.75 | 가장 긴 스트릭일 때 블랙홀 자전 빠르기 (0~1) |
| `MIX_SHARPNESS` | 2.5 | 여러 언어 색 경계의 선명함. 작을수록 뿌옇게 섞인다 |
| `COOL_TINT`, `COOL_MIX`, `COOL_DIM` | 붉은빛, 0.8, 0.5 | 다 식었을 때 섞는 색, 섞는 비율, 어두워지는 비율 |

깃허브 값 (같은 파일 아래쪽):

| 이름 | 기본값 | 설명 |
| --- | --- | --- |
| `CONTRIB_DAYS` | 7 | contribution을 세는 기간 (일). 크기와 색이 같이 쓴다 |
| `CONTRIB_FULL` | 70 | 최대 크기가 되는 contribution 수 |
| `MIN_SCALE`, `MAX_SCALE` | 0.55, 1.0 | 크기 범위 |
| `LANG_FALLBACK_DAYS` | 30 | 최근 7일에 언어를 알 수 있는 contribution이 없을 때 대신 보는 기간 (일) |
| `GITHUB_POLL_S` | 900 | 확인 주기 (초) |
| `MIX_TOP` | 3 | 색을 섞을 최대 언어 수 |
| `MIX_MIN_SHARE` | 0.12 | 이보다 비중이 작은 언어는 섞지 않음 |
| `WATCH_POLL_S`, `WATCH_REPOS` (C++) | 60, 10 | 새 커밋·PR 머지·릴리스 확인 주기 (초), 지켜볼 최근 저장소 수. Windows 배경화면에만 있음 (`wallpaper_cpp/src/github/triggers.cpp`) |
| `COOL_START_H`, `COOL_FULL_H` | 24, 168 | 식기 시작하는 시간, 다 식는 시간 (시간) |
| `STREAK_FULL`, `MAX_SPIN` | 14, 1.6 | 가장 빨리 도는 연속 작업일, 그때의 속도 배율 |
| 언어 색 표 | - | 언어별 색 (`wallpaper_cpp/src/scene/palette.cpp`) |

## 8. 성능

- 빛이 휘어 가는 길(슈바르츠실트 블랙홀의 빛 궤도)은 처음 한 번만 계산해서 표로 둔다. 매 프레임에는 원반 무늬 표를 원반 회전대로 돌려 읽기만 한다.
- 움직이는 픽셀(원반)만 매 프레임 계산하고, 번지는 빛·그림자처럼 고정된 부분은 색이나 크기가 바뀔 때만 다시 계산한다.
- Windows 배경화면은 GPU(내장 GPU 우선)로 그린다. 1920×1080 모니터 2대에서 CPU는 한 코어의 약 2.5%, GPU 약 6%, 메모리 약 76MB를 쓴다. (예전 Python 판은 모니터 1대에 한 코어의 약 60%를 썼다. 자세한 측정은 [wallpaper_cpp/README.md](wallpaper_cpp/README.md))
- 사건 효과는 CPU가 빛 점 목록만 만들고 GPU가 칠한다. 효과가 더하는 부하는 한 코어의 1% 미만이다.
- 크기가 바뀔 때는 새 크기의 그림을 낮은 우선순위 스레드에서 구운 뒤 바꿔 끼운다.
- **켜는 시간**: 빛 길 표·블랙홀 그림은 켤 때 한 번 구워서(864px 기준 약 0.5초) GPU로 올린다. 마지막으로 확인한 깃허브 값(언어·크기·스트릭 등)은 `%LOCALAPPDATA%\github_blackhole\state.json`에 저장해서, 켜자마자 그 크기·색·자전으로 시작한다. 폴더를 지워도 괜찮다.

## 9. 한계

- 공개 저장소에서 60일 동안 활동이 없으면 깃허브가 예약 워크플로를 자동으로 끈다. 메일이 오면 Actions 탭에서 다시 켜면 된다.

- 빛이 휘는 길은 실제로 계산하지만, 원반 무늬·밝기·색과 자전하는 블랙홀의 모양 등은 보기 좋게 만든 것이다. 무엇이 계산이고 무엇이 연출인지는 [2.6 물리](#26-물리-어떻게-계산했고-현실과-어디가-다른가)에 정리했다.
- 사건은 1분마다 확인하므로 푸시하고 최대 1분 뒤에 보인다. 최근 푸시한 저장소 10개만 지켜본다.
- 색은 저장소의 주 언어(깃허브가 정한, 코드가 가장 많은 언어) 하나로 센다. 한 저장소에서 다른 언어 파일을 고쳐도 주 언어로 들어간다.
- 사건 효과·식음·회전 속도는 PC 배경화면에만 있다. 프로필 GIF에는 없다.
- 열기와 스트릭은 잔디(하루 단위) 기준이라, 사건이 없을 때는 하루 단위로만 바뀐다.
- Ctrl + Alt + Q 말고는 스스로 꺼지지 않는다. 탐색기 재시작·Windows 업데이트로 바탕화면 창이 다시 만들어지거나, 모니터를 꽂고 빼거나 해상도를 바꾸거나, 그리다가 오류가 나도 몇 초 뒤 다시 붙는다. 다만 10분 안에 오류로 5번 멈추면 계속 죽으면서 CPU를 쓰지 않게 포기한다.
- 언제 왜 다시 붙었는지는 `%LOCALAPPDATA%\github_blackhole\blackhole_cpp.log`에 남는다. 오류면 어디서 났는지도 같이 남는다. 블랙홀이 안 보이면 이 파일부터 열어 보면 된다.
- contribution은 깃허브가 집계하는 기준을 따른다. 기본 브랜치가 아닌 브랜치나 포크에 한 커밋 등은 잔디처럼 세지지 않는다.
- 프로필 `.gif`는 256색이라 은은한 빛 부분에 계단이 살짝 보일 수 있다(`.webp`는 괜찮다). 깃허브 이미지 캐시 때문에 갱신이 몇 분 늦게 보일 수 있다.
- 예전 Python 판에 있던 오버레이 모드(모든 창 위에 띄우기)는 C++ 판에 없다. 확인용으로는 `--window`를 쓴다.
