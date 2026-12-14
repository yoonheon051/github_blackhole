<div align="center">

# github_blackhole

**A black hole that grows with your GitHub activity**

The languages you've been using color its accretion disk, and it grows with your contributions over the last 7 days.<br>
Decorate your GitHub profile and your PC wallpaper, all from one repo.

[한국어](README.md) · [Make your own](#make-your-own-3-steps) · [Details](#how-it-works)

<img src="https://raw.githubusercontent.com/yoonheon051/github_blackhole/output/blackhole.webp" width="100%" alt="yoonheon051's black hole">

<sub>↑ The author's (yoonheon051) live black hole, redrawn every 6 hours.</sub>

</div>

## Features

- **Languages blend**: Languages of the repos you contributed to in the last 7 days (commits, PRs, reviews, issues) are mixed by share. Instead of averaging into a muddy color, each language owns a slice of the disk and they swirl together, blending at the edges.
- **It shrinks when you rest**: Size is based on the **last 7 days** of contributions, not lifetime totals. Busy week, big hole. Quiet week, it shrinks back.
- **It reacts to your GitHub activity** (PC wallpaper): push commits and gas spirals in and fades out at the horizon; merge a PR or publish a release and a hot spot flares as it orbits the inner disk. Rest for days and the disk cools to a dim red; keep a streak going and it spins faster, and the hole itself starts spinning (its shadow flattens on one side, like a Kerr black hole). Today's contributions drift in as small specks of light, and background stars bend around the hole.
- **Seamless loop**: The spinning disk loops without a visible seam.
- **Same hole on your profile and your PC**: The profile GIF and the PC live wallpaper (behind your Windows desktop icons, or on GNOME on Linux) are drawn by the same rules.
- **Light on your PC**: The Windows wallpaper is C++ / Direct3D 11 and draws on the integrated GPU. **One exe (about 800 KB), no Python, about 2–3% of one CPU core.**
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

### By GitHub activity (PC wallpaper)

<img src="docs/gallery/events.png" width="100%" alt="effects for commits, PR merges, releases and rest">

### A year of contributions: the galaxy band (Windows wallpaper)

<img src="docs/galaxy_band.png" width="100%" alt="the Milky Way crossing the screen diagonally behind the black hole">

## Make your own (3 steps)

1. **Fork** this repo (keeping the name `github_blackhole` is recommended).
2. In your fork, open the **Actions** tab, enable workflows (`I understand my workflows...`), then run **profile blackhole → Run workflow** once. About a minute later your black hole appears on the `output` branch, and it refreshes every 6 hours from then on.
3. Add this to your profile repo (`<you>/<you>`) `README.md`, replacing `<you>` with your username. Pick one of two versions:
   - Black hole only (840×300):
     ```markdown
     <img src="https://raw.githubusercontent.com/<you>/github_blackhole/output/blackhole.webp" width="100%" alt="github blackhole">
     ```
   - With the Milky Way (your last year of contributions) crossing behind the black hole (840×384):
     ```markdown
     <img src="https://raw.githubusercontent.com/<you>/github_blackhole/output/blackhole_galaxy.webp" width="100%" alt="github blackhole">
     ```
   - These are animated WebP: smoother than GIF (which is limited to 256 colors), and rendered at 2x (1680×600, galaxy 1680×768) so they stay sharp on high-DPI screens. A `.gif` with the same name is there too, for places that can't show WebP.

That's it.

**Optional: count private activity.** Create a classic PAT with `repo` and `read:user` scopes and add it to your fork under **Settings → Secrets and variables → Actions** as `BLACKHOLE_TOKEN`. Without it, only public repos and public contributions are counted.

## How it works

**Color.** Same window as the size: your contributions from the last 7 days (commits, PRs, reviews, issues) are counted per repo via GraphQL `contributionsCollection`, one point each, and added to that repo's primary language. Repos only your teammates pushed to don't count, and commits follow the contribution graph rules (your commits on the default branch). If the last 7 days have no contributions in repos with a language, the window widens to 30 days. Up to 3 top languages with at least a 12% share are kept, and their [GitHub linguist colors](https://github.com/github-linguist/linguist) are mixed on the disk. Unknown languages fall back to orange.

**Size.** Contributions from the last 7 days are fetched via the GraphQL contribution calendar (same count as your contribution graph). 0 → smallest (0.55), 70+ (about 10/day) → largest (1.0), on a log curve so the first few contributions matter most.

| Contributions in last 7 days | 0 | 1 | 3 | 7 | 15 | 30 | 70+ |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Size | 0.55 | 0.60 | 0.67 | 0.74 | 0.82 | 0.90 | 1.00 |

**Rendering.** A pure-numpy renderer modeled on NASA's black hole visualization. Light paths around a Schwarzschild black hole are traced once at startup, so the far side of the disk bends up over the shadow and its underside shows as a ring below, just like the real thing. The disk's streaks are procedural, not a gas simulation. Only moving pixels are recomputed per frame.

## Outputs on the `output` branch

| File | Size | Use |
| --- | --- | --- |
| `blackhole.gif` | 840×300, ~1 MB | Profile README (black hole only) |
| `blackhole.webp`, `blackhole_galaxy.webp` | 1680×600 / 1680×768 | Same images as animated WebP at 2x: no 256-color banding, sharp on high-DPI screens (recommended) |
| `blackhole_galaxy.gif` | 840×384 | Profile README, with the Milky Way crossing right behind the black hole, lensed into an Einstein ring around the shadow (`--no-einstein` for the old look). Same band as the wallpaper; with a streak of 7+ days a satellite circles today's star once per loop. No event effects |
| `status.json` | - | Current languages, 7-day contributions, size, streak, idle hours, today's contributions, update time (the Linux wallpaper reads it when `gh` isn't available) |

URL pattern: `https://raw.githubusercontent.com/<you>/github_blackhole/output/<file>`

## Windows live wallpaper

An animated black hole drawn behind your desktop icons (WorkerW layer, Windows 11 24H2 compatible). Every monitor gets its own black hole at its center, and each one pauses while a maximized or fullscreen window covers it. Quit with `Ctrl + Alt + Q`.

It also reacts to what you do on GitHub. Every minute it checks the `pushed_at` time of your 10 most recently pushed repos (the events feed can lag by hours) and looks up what changed:

| Event | Effect |
| --- | --- |
| New commits by you (up to 8) | That many blobs of gas spiral in slowly, heating up. Past the innermost stable orbit (ISCO) they plunge, then redden and fade from gravitational redshift before the horizon |
| PR merged | A hot spot orbits the inner edge of the disk, about one lap every 3 s (about 7 s) |
| Release published | Two brighter hot spots on opposite sides (about 10 s) |
| New repo | Six blobs of gas |

Anything behind the hole is hidden by the shadow, and its lensed image sweeps over the top of the ring instead. Hot spots flicker each lap from Doppler beaming: bright and blue on the approaching (left) side, dim and red on the receding side, like the flares seen around Sgr A*. There are no jets: real black holes do launch them, but Gargantua is a quiet, low-accretion black hole without one.

From 24 hours after your last active day, the disk slowly cools until it is a dim red at 7 days; any new event heats it right back up. A streak of consecutive active days makes it spin faster, up to 1.6x at 14 days, and spins up the hole itself (spin 0.75 at 14 days): the shadow shifts right and flattens on the approaching side, and the disk's inner edge moves closer. The shadow's edges match a real Kerr black hole; its shape in between is approximated. Each of today's contributions (up to 24) adds a speck of light that spirals in from the outer disk over about a minute, then reappears outside. Background starlight is lensed with the same light paths as the disk, stretching nearby stars into arcs and forming an Einstein ring.

Your last year of contributions crosses the screen like the real Milky Way, from the lower left (a year ago) to the upper right (today), passing right behind the black hole, so its lens wraps the band into an Einstein ring around the shadow with a flipped image inside it (`--no-einstein` for the old look). One star per day; active days grow from dim stars to bright clusters using the same four levels as GitHub's graph. Busier periods make the band brighter and denser, your busiest stretch becomes the warm galactic core, a broken dark dust lane runs down the middle, and busy weeks add red hydrogen clouds and nebulae in your language colors. Stars cool to a dim red with the disk when you rest. `--flat-band` brings back the thin band above the taskbar. With a streak of 7 days or more, a satellite circles today's star. Events show up there too: commits fall into today's star as a meteor shower, a merged PR sets off a supernova and a blooming nebula, a release sends a comet across the band, and a new repo forms a ringed planet. The still parts are drawn only when your GitHub values change, and the band is not redrawn while nothing moves, so it adds almost no load. Details in [wallpaper_cpp/README.md](wallpaper_cpp/README.md).

The Windows wallpaper is a single `blackhole.exe` (C++ / Direct3D 11, GPU-rendered, about 2.5% of one CPU core). No Python or Visual Studio needed: download it from the [`wallpaper` release](../../releases/tag/wallpaper). On a fork, run the `wallpaper exe` workflow once from the Actions tab to get your own release.

```powershell
gh auth login                                # private repos/contributions count too
.\blackhole.exe                              # quit with Ctrl+Alt+Q
.\wallpaper_cpp\tools\set_startup.ps1        # start at login (put the exe in wallpaper_cpp\bin first)
```

Test options: `.\blackhole.exe --window --lang Python:3,Kotlin:2 --contrib 40`, `--demo` (fake commits, merges and releases every few seconds), `--streak 10`, `--today 8`, `--idle 168` (fully cooled). More in [wallpaper_cpp/README.md](wallpaper_cpp/README.md).

## Linux live wallpaper (Ubuntu 24.04 GNOME)

GNOME on Wayland doesn't let apps sit behind the desktop icons, so the Windows approach doesn't work there. `blackhole_linux.py` uses the same renderer instead:

- `python3 blackhole_linux.py` draws one still at your monitor resolution and sets it as the GNOME background.
- `python3 blackhole_linux.py --video` renders a seamless 12-second loop (WebM/VP9, encoded with GStreamer, no ffmpeg) and sets it as the video of the [Hanabi](https://github.com/jeffshee/gnome-ext-hanabi) live wallpaper extension. Use Hanabi's `gnome-46` branch on Ubuntu 24.04.
- Add `--loop` to re-check GitHub every 15 minutes. With `--video` the loop is only re-rendered when language, size, streak or cooling changes (about 50 s at 1080p).
- With a logged-in `gh` it reads your data directly (private contributions, streak, idle time). Without `gh` it reads `status.json` from the `output` branch (languages and 7-day contributions only).
- A C++ build with the same options, files and wallpaper backup is in `wallpaper_cpp/linux` (`blackhole_linux`). It renders with the same OpenGL ES renderer as the profile GIF, headless through EGL (GPU if present, otherwise Mesa on the CPU), needs no Python, and makes the 1080p loop in about 22 s on 4 CPU cores (about 50 s for the Python script). Build: `cmake -S wallpaper_cpp/linux -B build_linux && cmake --build build_linux`, then `./build_linux/blackhole_linux --video`.
- `--restore` puts your original background back.

```bash
sudo apt install python3-numpy python3-pil gstreamer1.0-plugins-good libgtk-4-media-gstreamer
python3 blackhole_linux.py --video
gnome-extensions enable hanabi-extension@jeffshee.github.io   # on Wayland, log out and back in first
```

See [section 7.1 of the Korean README](README.md#71-리눅스-우분투-2404-gnome) for installing Hanabi without meson and a systemd user service for auto-refresh. Activity effects (commits, merges, releases, today's light) are Windows-only.

## Local preview

```bash
pip install numpy pillow
python tools/make_profile.py --lang Python:3,Kotlin:2 --contrib 40 --out dist/blackhole.gif
python tools/make_profile.py --login <you> --out dist/blackhole.gif   # real data, needs gh CLI
python tools/make_profile.py --out dist/blackhole.gif --galaxy-out dist/blackhole_galaxy.gif   # both versions (galaxy needs the C++ frames program)
```

## Files

| File | Role |
| --- | --- |
| `render.py` | Black hole and space background renderer (numpy only) |
| `triggers.py` | GitHub languages → colors, 7-day contributions → size |
| `wallpaper_cpp/` | Windows live wallpaper (C++ / Direct3D 11) |
| `blackhole_linux.py` | Linux (GNOME) wallpaper: still background or a looping video for Hanabi |
| `tools/make_profile.py` | Profile GIF and `status.json` |
| `.github/workflows/profile.yml` | Regenerates everything every 6 hours into the `output` branch |
| `.github/workflows/wallpaper_exe.yml` | Builds `blackhole.exe` into the `wallpaper` release |

## Limitations

- Activity effects, cooling and spin speed are wallpaper-only; the profile GIF doesn't have them. Effects show up to a minute after you push.
- Contributions follow GitHub's own counting rules (e.g. commits outside the default branch or in forks may not count).
- The GIF uses 256 colors, so soft glows may show slight banding. GitHub's image cache can delay updates by a few minutes.
- The wallpaper only stops on `Ctrl + Alt + Q`. If Explorer or a Windows update recreates the desktop window, monitors or resolution change, or drawing throws an error, it reattaches a few seconds later (it gives up after 5 errors within 10 minutes). Every restart, with the error if there was one, is logged to `%LOCALAPPDATA%\github_blackhole\blackhole_cpp.log`.
- GitHub disables scheduled workflows in public repos after 60 days without activity. If you get the email, re-enable it in the Actions tab.
