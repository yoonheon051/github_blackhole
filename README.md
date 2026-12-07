# github_blackhole

![블랙홀 배경화면 미리보기](docs/hero.png)

깃허브 활동과 Claude 사용량에 따라 모습이 바뀌는 **움직이는 블랙홀 배경화면**이다.
바탕화면 아이콘 뒤, 별이 박힌 우주 배경 위에 블랙홀이 떠 있고 강착원반이 계속 돈다.
최근에 작업한 언어가 빛의 색을 정하고, Claude를 많이 쓸수록 블랙홀이 커진다.

---

## 1. 개요

| 항목 | 내용 |
| --- | --- |
| 형태 | Windows 배경화면 (바탕화면 아이콘 뒤에 그림) |
| 모양 | 인터스텔라의 가르강튀아를 참고한 블랙홀. 비스듬히 지나는 원반 선 + 검은 원을 감싸는 빛 고리 |
| 색 트리거 | 깃허브에서 최근 푸시한 저장소들의 주 언어 |
| 크기 트리거 | 최근 5시간 동안 쓴 Claude Code 토큰 양 |
| 실행 환경 | Windows 11, Python 3.13, numpy |
| 종료 | `Ctrl + Alt + Q` (끄면 원래 배경화면으로 돌아감) |

## 2. 동작 방식

### 2.1 색: 깃허브 언어

- `gh` CLI로 최근 푸시한 저장소 20개를 가져온다.
- 최근 14일 안에 푸시한 저장소만 보고, 저장소마다 주 언어에 점수를 준다. 최근일수록 점수가 크다 (`exp(-지난 일수 / 3)`).
- 점수가 가장 큰 언어의 깃허브 공식 색이 블랙홀 빛의 색이 된다. 블랙홀 주변 배경 빛도 같은 색으로 물든다.
- 15분마다 다시 확인하고, 색이 바뀌면 몇 초에 걸쳐 서서히 섞인다.
- 언어를 알 수 없으면 기본색(주황)을 쓴다.

### 2.2 크기: Claude 사용량

- `~/.claude/projects` 아래 Claude Code 대화 기록(`*.jsonl`)에서 최근 5시간 동안 쓴 토큰을 센다. Claude 사용 한도가 5시간 단위라서 기간을 맞췄다.
- 입력 + 캐시 생성 + 출력 토큰만 센다. 캐시에서 다시 읽은 토큰은 뺀다.
- 0 토큰이면 최소 크기(0.55), 200만 토큰이면 최대 크기(1.0)이다. 그 사이는 로그 비율로 커진다.
- 1분마다 새로 추가된 기록만 이어서 읽는다. 시간이 지나 기록이 5시간 밖으로 빠지면 블랙홀이 다시 작아진다.
- claude.ai 웹·앱 채팅 사용량은 PC에 기록이 남지 않아서 반영되지 않는다.

### 2.3 화면

- 바탕화면 아이콘 뒤 레이어(WorkerW)에 창을 붙여서 배경화면처럼 보이게 한다. Windows 11 24H2 이후 구조에 맞춰 layered 자식 창으로 그린다.
- 창을 최대화하거나 전체화면 앱이 바탕화면을 가리면 그리기를 멈춘다. 이때 CPU 사용량은 0%다.
- `--overlay` 옵션으로 실행하면 모든 창 위에 떠 있는 시메지 모드로 동작한다. 클릭은 뒤의 창으로 통과한다.

## 3. 언어별 색상

> 임시 미리보기다. `tools/make_previews.py`로 다시 만들 수 있다.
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
    <td align="center"><img src="docs/colors/csharp.png" width="240"><br><b>C#</b><br><code>#178600</code></td>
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

표에 없는 언어 중 `triggers.py`의 `LANG_COLORS`에 있는 것(PowerShell, Ruby, PHP, Svelte, Lua, R, Scala, Objective-C, Batchfile)도 같은 방식으로 색이 정해진다. 목록에 없는 언어는 기본색을 쓴다.

## 4. 파일 구성

| 파일 | 역할 |
| --- | --- |
| `blackhole.py` | 블랙홀 그리기, 배경화면 모드, 오버레이 모드 |
| `triggers.py` | 깃허브 언어 → 색, Claude 사용량 → 크기 |
| `run_blackhole.bat` | 실행 파일 (콘솔 창 없이 실행) |
| `tools/make_previews.py` | README 미리보기 이미지 생성 |
| `docs/` | README 이미지 |
| `_lib/` | numpy 설치 위치 (git 제외) |
| `status.txt` | 현재 언어·토큰·크기를 1분마다 기록 (git 제외) |

## 5. 설치와 실행

1. Python 3.13을 설치한다.
2. 이 폴더 안 `_lib`에 numpy를 설치한다.
   ```powershell
   python -m pip install --target _lib numpy
   ```
3. 깃허브 CLI에 로그인한다. 비공개 저장소도 언어 계산에 들어간다.
   ```powershell
   gh auth login
   ```
4. `run_blackhole.bat`을 더블클릭한다.
5. 부팅할 때 자동으로 켜려면 `run_blackhole.bat` 바로가기를 시작프로그램 폴더(`shell:startup`)에 넣는다. 부팅 직후 바탕화면이 늦게 뜨는 경우를 대비해 최대 60초까지 기다렸다가 붙는다.

### 테스트용 옵션

트리거 값을 직접 지정해서 색과 크기를 미리 볼 수 있다.

```powershell
pythonw blackhole.py --lang Kotlin --tokens 1500000
```

| 옵션 | 설명 |
| --- | --- |
| `--lang <언어>` | 깃허브 대신 지정한 언어 색을 쓴다 |
| `--tokens <수>` | Claude 사용량 대신 지정한 토큰 수로 크기를 정한다 |
| `--overlay` | 배경화면 대신 모든 창 위에 띄운다 |
| `--bench` | 한 프레임 계산 시간만 재고 끝낸다 |

## 6. 설정값

`blackhole.py` 위쪽:

| 이름 | 기본값 | 설명 |
| --- | --- | --- |
| `SIZE_RATIO` | 0.8 | 화면 높이 대비 블랙홀 최대 크기 |
| `FPS` | 30 | 초당 프레임 수. 낮추면 CPU를 덜 쓴다 |
| `SPIN_SPEED` | 0.9 | 원반 회전 속도 |
| `PITCH_DEG` | 4.5 | 앞으로 숙인 각도. 0이면 정확히 옆모습 |
| `ROLL_DEG` | 12 | 원반 선이 기울어진 각도. 0이면 수평 |
| `HORIZON` | 0.24 | 사건의 지평선(검은 원) 크기 |

`triggers.py` 위쪽:

| 이름 | 기본값 | 설명 |
| --- | --- | --- |
| `USAGE_WINDOW_H` | 5 | Claude 사용량을 세는 기간 (시간) |
| `USAGE_FULL` | 2,000,000 | 최대 크기가 되는 토큰 수 |
| `MIN_SCALE`, `MAX_SCALE` | 0.55, 1.0 | 크기 범위 |
| `GITHUB_DAYS` | 14 | 언어 계산에 넣는 기간 (일) |
| `GITHUB_POLL_S`, `USAGE_POLL_S` | 900, 60 | 확인 주기 (초) |
| `LANG_COLORS` | - | 언어별 색 |

## 7. 성능

- 움직이는 픽셀(원반, 고리)만 매 프레임 계산하고, 번지는 빛·소용돌이처럼 고정된 부분은 색이나 크기가 바뀔 때만 다시 계산한다. 매 프레임 계산은 약 3ms다.
- 바탕화면이 보이는 동안 CPU는 한 코어의 약 60%를 쓴다. 대부분 매 프레임 큰 영역을 화면에 복사하는 비용이다.
- 크기가 바뀔 때는 새 크기의 그림을 백그라운드 스레드에서 준비한 뒤 바꿔 끼운다.

## 8. 한계

- 실제 중력렌즈 계산이 아니라 가르강튀아의 모양을 흉내 낸 그림이다.
- 블랙홀은 주 모니터 중앙에만 그린다. 다른 모니터에는 별 배경만 나온다.
- 탐색기(explorer.exe)가 재시작되면 블랙홀이 꺼진다. 다시 실행해야 한다.
- claude.ai 웹·앱 사용량은 크기에 반영되지 않는다.
- Python 3.13용 numpy를 쓴다. 다른 버전의 Python을 쓰려면 `_lib`를 그 버전으로 다시 설치해야 한다.
