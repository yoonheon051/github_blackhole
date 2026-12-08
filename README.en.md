<div align="center">

# github_blackhole

**A black hole that grows with your GitHub activity**

The languages you've been using color its accretion disk, and it grows with your contributions over the last 7 days.<br>
GitHub profile · Windows live wallpaper · Android wallpaper/widget, all from one repo.

[한국어](README.md) · [Make your own](#make-your-own-3-steps) · [Details](#how-it-works)

<img src="https://raw.githubusercontent.com/yoonheon051/github_blackhole/output/blackhole.gif" width="100%" alt="yoonheon051's black hole">

<sub>↑ The author's (yoonheon051) live black hole, redrawn every 6 hours.</sub>

</div>

## Features

- **Languages blend**: Languages from your recently pushed repos are mixed by share. Instead of averaging into a muddy color, each language owns a slice of the disk and they swirl together, blending at the edges.
- **It shrinks when you rest**: Size is based on the **last 7 days** of contributions, not lifetime totals. Busy week, big hole. Quiet week, it shrinks back.
- **Seamless loop**: The spinning disk loops without a visible seam.
- **Same hole everywhere**: Profile GIF, a Windows live wallpaper (behind your desktop icons), and Android wallpaper / lock screen / widget images, all drawn by the same rules.
- **Just fork it**: GitHub Actions draws and refreshes it. No server, no token required.

### By language mix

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

### By contributions in the last 7 days

<img src="docs/gallery/sizes.png" width="100%" alt="size by contribution count">

## Make your own (3 steps)

1. **Fork** this repo (keeping the name `github_blackhole` is recommended).
2. In your fork, open the **Actions** tab, enable workflows (`I understand my workflows...`), then run **profile blackhole → Run workflow** once. About a minute later your black hole appears on the `output` branch, and it refreshes every 6 hours from then on.
3. Add this to your profile repo (`<you>/<you>`) `README.md`, replacing `<you>` with your username:
   ```markdown
   <img src="https://raw.githubusercontent.com/<you>/github_blackhole/output/blackhole.gif" width="100%" alt="github blackhole">
   ```

That's it.

**Optional: count private activity.** Create a classic PAT with `repo` and `read:user` scopes and add it to your fork under **Settings → Secrets and variables → Actions** as `BLACKHOLE_TOKEN`. Without it, only public repos and public contributions are counted.

## How it works

**Color.** The 20 most recently pushed repos are fetched. Repos pushed within the last 14 days score their primary language with `exp(-days_ago / 3)`. Up to 3 top languages with at least a 12% share are kept, and their [GitHub linguist colors](https://github.com/github-linguist/linguist) are mixed on the disk. Unknown languages fall back to orange.

**Size.** Contributions from the last 7 days are fetched via the GraphQL contribution calendar (same count as your contribution graph). 0 → smallest (0.55), 70+ (about 10/day) → largest (1.0), on a log curve so the first few contributions matter most.

| Contributions in last 7 days | 0 | 1 | 3 | 7 | 15 | 30 | 70+ |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Size | 0.55 | 0.60 | 0.67 | 0.74 | 0.82 | 0.90 | 1.00 |

**Rendering.** A pure-numpy renderer inspired by Gargantua from *Interstellar*. It is not a real ray-traced lensing simulation, just a stylized look-alike. Only moving pixels are recomputed per frame.

## Outputs on the `output` branch

| File | Size | Use |
| --- | --- | --- |
| `blackhole.gif` | 840×300, ~1 MB | Profile README |
| `phone/wallpaper.png` | 1080×2400 | Android home / lock screen (hole placed low to avoid the clock) |
| `phone/widget.png`, `phone/widget_wide.png` | 800×800, 1200×560 | Widgets (with language and contribution caption) |
| `status.json` | - | Current languages, 7-day contributions, size, update time |

URL pattern: `https://raw.githubusercontent.com/<you>/github_blackhole/output/<file>`

On Android, apps like **MacroDroid** or **Tasker** can download the wallpaper periodically and set it, and **KWGT** can show the widget image or read `status.json`. See [section 5 of the Korean README](README.md#5-폰-배경화면위젯-android) for step-by-step setup.

## Windows live wallpaper

An animated black hole drawn behind your desktop icons (WorkerW layer, Windows 11 24H2 compatible). It pauses when a maximized or fullscreen window covers the desktop, and quits with `Ctrl + Alt + Q`.

```powershell
python -m pip install --target _lib numpy   # Python 3.13
gh auth login                                # private repos/contributions count too
run_blackhole.bat
```

Test options: `pythonw blackhole.py --lang Python:3,Kotlin:2 --contrib 40`, `--overlay` (floats above all windows, click-through), `--bench`.

## Local preview

```bash
pip install numpy pillow
python tools/make_profile.py --lang Python:3,Kotlin:2 --contrib 40 --out dist/blackhole.gif
python tools/make_profile.py --login <you> --out dist/blackhole.gif   # real data, needs gh CLI
```

## Files

| File | Role |
| --- | --- |
| `render.py` | Black hole and space background renderer (numpy only) |
| `triggers.py` | GitHub languages → colors, 7-day contributions → size |
| `blackhole.py` | Windows wallpaper / overlay modes |
| `tools/make_profile.py` | Profile GIF + phone images |
| `.github/workflows/profile.yml` | Regenerates everything every 6 hours into the `output` branch |

## Limitations

- Contributions follow GitHub's own counting rules (e.g. commits outside the default branch or in forks may not count).
- The GIF uses 256 colors, so soft glows may show slight banding. GitHub's image cache can delay updates by a few minutes.
- GitHub disables scheduled workflows in public repos after 60 days without activity. If you get the email, re-enable it in the Actions tab.
