<div align="center">

# github_blackhole

**A black hole that grows with your GitHub activity**

The language you've been using most colors its accretion disk, and it grows with your contributions over the last 7 days.<br>
Decorate your GitHub profile and your PC wallpaper, all from one repo.

[한국어](README.md) · [Make your own](#make-your-own-3-steps) · [Details](#how-it-works)

<img src="https://raw.githubusercontent.com/yoonheon051/github_blackhole/output/blackhole.webp" width="100%" alt="yoonheon051's black hole">

<sub>↑ The author's (yoonheon051) live black hole, redrawn every 6 hours.</sub>

</div>

## Features

- **Your top language colors the disk**: The disk takes the color of the language you used most in the repos you contributed to in the last 7 days (commits, PRs, reviews, issues). On the PC wallpaper every repo also orbits as an S-star in its own language color, so your other languages show up too.
- **It shrinks when you rest**: Size is based on the **last 7 days** of contributions, not lifetime totals. Busy week, big hole. Quiet week, it shrinks back.
- **It reacts to your GitHub activity** (PC wallpaper): push commits and gas spirals in and fades out at the horizon; merge a PR or publish a release and a hot spot flares as it orbits the inner disk. Rest for days and the disk cools to a dim red; keep a streak going and it spins faster, and the hole itself starts spinning (its shadow flattens on one side, like a Kerr black hole). Today's contributions drift in as small specks of light, and background stars bend around the hole.
- **Seamless loop**: The spinning disk loops without a visible seam.
- **Same hole on your profile and your PC**: The profile GIF and the PC live wallpaper (behind your Windows desktop icons, or on GNOME on Linux) are drawn by the same rules.
- **Light on your PC**: The Windows wallpaper is C++ / Direct3D 11 and draws on the integrated GPU. **One exe (about 900 KB), no Python, about 3–4% of one CPU core.**
- **Just fork it**: GitHub Actions draws and refreshes it. No server, no token required.

### By top language (PC wallpaper)

<table>
  <tr>
    <td align="center"><img src="docs/gallery/python.webp" width="400"><br>Python</td>
    <td align="center"><img src="docs/gallery/cpp.webp" width="400"><br>C++</td>
  </tr>
  <tr>
    <td align="center"><img src="docs/gallery/go.webp" width="400"><br>Go</td>
    <td align="center"><img src="docs/gallery/java.webp" width="400"><br>Java</td>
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

**Color.** Same window as the size: your contributions from the last 7 days (commits, PRs, reviews, issues) are counted per repo via GraphQL `contributionsCollection`, one point each, and added to that repo's primary language. Repos only your teammates pushed to don't count, and commits follow the contribution graph rules (your commits on the default branch). The top language's [GitHub linguist color](https://github.com/github-linguist/linguist) paints the whole disk, as long as it has at least a 12% share. With no known language in the last 7 days, the disk uses the default color, a light pink (`#FFBBEE`) picked to be as far as possible from all 26 language colors. After 7 fully idle days the wallpaper's disk has cooled as well, so there it looks dim red instead.

**Size.** Contributions from the last 7 days are fetched via the GraphQL contribution calendar (same count as your contribution graph). 0 → smallest (0.55), 70+ (about 10/day) → largest (1.0), on a log curve so the first few contributions matter most.

| Contributions in last 7 days | 0 | 1 | 3 | 7 | 15 | 30 | 70+ |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Size | 0.55 | 0.60 | 0.67 | 0.74 | 0.82 | 0.90 | 1.00 |

**Rendering.** Modeled on NASA's black hole visualization. The Windows wallpaper, the Linux wallpaper and the profile images are all drawn in C++ (`wallpaper_cpp/`); there is no Python left (the profile program also writes the GIF/WebP itself). Light paths are traced once at startup and baked into tables, so each frame only rotates the disk texture and draws the moving effects.

### The physics: what's computed and what isn't

The picture is a physically computed skeleton with an artistic skin on top. The code is in `wallpaper_cpp/src/physics/blackhole_model.cpp`. Lengths are in Schwarzschild radii (rs, the event horizon radius).

**Computed**

| What | How |
| --- | --- |
| Light paths | The photon orbit equation around a non-spinning (Schwarzschild) black hole, `u'' = -u + 1.5u²` with u = rs/r, solved with RK4 for about 2,350 impact parameters b (0.01–300 rs). The table stores how far each ray is deflected and where it crosses the disk plane. Rays that fall in stay black |
| Three disk images | The disk is viewed from 7° above its plane (`DISK_INCL_DEG`). For each pixel the ray's first crossing of the disk plane (k=0, the direct view), its crossing after half an orbit (k=1, the far side arching over the shadow and the ring below it) and after another half (k=2, a thin ring just outside the shadow) are found. The disk is opaque, so nearer images hide farther ones. The "far side bends up over the shadow" look comes straight from this |
| Shadow size | The shadow radius is the critical impact parameter b = 1.5·√3 ≈ 2.598 rs (`B_CRIT`), the exact theoretical value, drawn at `HORIZON` (0.24 of the window radius × size) |
| Disk rotation | `SPIN_SPEED` (0.9 rad/s) at the inner edge, slowing as r^-1.5 outward (Keplerian), so the streaks shear from the inside out |
| Inner edge with spin | The innermost stable circular orbit (ISCO) for spin a uses the exact Bardeen formula (6 M = 3 rs at a = 0, about 3.16 M at a = 0.75) |
| Shadow edges with spin | The prograde and retrograde photon orbit radii of a Kerr black hole in its equatorial plane are computed exactly, and the shadow's left (approaching) and right edges are placed there |
| Background lensing, Einstein ring | Using the deflection angle α(b) from the same table, the starlight seen at b comes from b − D·α(b), where D, the observer distance, is `LENS_A` (9 rs). Light from directly behind the hole spreads into a ring where b = D·α, at b ≈ 5.12 rs (about 1.97× the shadow radius), and inside it the sky from the opposite side appears flipped. The galaxy band passes right behind the hole, so the ring is made of Milky Way light |
| Effects crossing behind | Gas blobs and hotspots use the same table to find their k=0/1/2 images, so a blob going behind the hole shows up arching over the shadow |

**Different from reality**

| What | Here | In reality |
| --- | --- | --- |
| Doppler beaming | The approaching (left) side is 12% brighter (`DOPPLER`); color doesn't change | The inner disk moves at close to half the speed of light. The approaching side is several to tens of times brighter and bluer, the receding side dim and red. *Interstellar* left this out for looks too. Only the event hotspots flicker somewhat closer to this |
| Gravitational redshift | None on the disk. Only infalling gas blobs redden and dim inside the ISCO, as an imitation | The inner disk is redder and dimmer |
| Disk color | GitHub color of your top language | Blackbody color set by temperature. Mostly X-ray (stellar-mass) or ultraviolet (supermassive); to the eye a bluish white |
| Brightness profile | Falls off as `(r_in/r)^0.4`, so it stays fairly bright out to the edge | Thin-disk theory (Novikov–Thorne) falls roughly as r^-3 and goes to zero at the inner edge: closer to a narrow bright ring |
| Inner edge | 2.3 rs without spin (`R_IN`); with spin, 2.3 × (ISCO/6)^0.6, deliberately softened | Without spin there's no disk inside the ISCO at 3 rs. This picture draws the disk 0.7 rs further in |
| Disk streaks | A precomputed noise texture (`physics/disk_noise_data.h`) rotated at Keplerian speed, two layers crossfading every 9 s so it never winds up forever | Gas clumping and tearing apart through magnetic turbulence; simulating it takes a supercomputer |
| Disk thickness | Zero | Thin, but with real thickness, puffing up near the center |
| Spinning black hole | Light paths stay Schwarzschild; the image is warped so only the shadow's edges match Kerr values | Light paths themselves are twisted (frame dragging), and the disk images distort asymmetrically |
| Observer distance | Disk and shadow assume an observer infinitely far away; only the background lensing puts the observer at 9 rs | One observer sees both. With an observer at infinity the Einstein ring moves infinitely far from the shadow, off screen; an observer truly at 9 rs would see the disk much larger and distorted by perspective. The two are split so the ring sits around the shadow |
| Lensing math | Small-angle formula (source = b − D·α), not accurate at a distance as close as 9 rs. Multiply-wound star images just outside the shadow are left out | Exact lensing traces every star ray all the way, like the disk |
| Photon ring | A hand-shaped Gaussian line at b ≈ 1.004·b_crit plus a soft halo around it | The real photon ring is a stack of ever-thinner images of the disk (k = 2 and up). Only up to k = 2 is computed; the line stands in for the rest |
| Brightness balance | Disk, stars and Milky Way are all visible together. The language-colored glow around the hole is decoration | The disk is so much brighter than the Milky Way that with the disk properly exposed the stars and band vanish |
| Cooling, spin speed, size | Driven by idle time, streak and contribution count | Staging for GitHub activity. A real black hole's size is set by its mass, and the disk's speed by its size |
| Galaxy band | One star per day; the busiest period becomes the galactic bulge, busy weeks get red hydrogen clouds. It looks like the Milky Way but is laid out from your contribution data | The bulge and nebulae sit where the real stars and gas are |

## Outputs on the `output` branch

| File | Size | Use |
| --- | --- | --- |
| `blackhole.gif` | 840×300, ~1 MB | Profile README (black hole only) |
| `blackhole.webp`, `blackhole_galaxy.webp` | 1680×600 / 1680×768 | Same images as animated WebP at 2x: no 256-color banding, sharp on high-DPI screens (recommended) |
| `blackhole_galaxy.gif` | 840×384 | Profile README, with the Milky Way crossing right behind the black hole, lensed into an Einstein ring around the shadow (`--no-einstein` for the old look). Same band as the wallpaper, still (no event effects); the black hole sits in the middle of the image |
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

Each repo you contributed to in the last 7 days also becomes an S-star (up to 8, busiest first), orbiting the hole on a long Kepler ellipse like the S2 star around Sgr A*: colored by the repo's main language, sized by its activity, with an orbit fixed by the repo's name. It speeds up near the hole, and when it passes behind it the lens makes a brighter outer image and a faint one on the far side. A lap takes 30 s to a minute instead of the real decade or so, and the stars dim with the disk when you rest.

Leftover work branches form an asteroid belt: one rock per branch across your own repos (up to 120), on a ring tilted away from the disk but turning the same way. Each repo's default branch, the auto-generated `output` and `gh-pages` branches, forks and archived repos don't count. Create a branch and a rock appears; delete one and a rock spirals into the disk, heats up and flashes out. It is checked every minute. S-stars and the belt are on the Windows wallpaper only.

Anything behind the hole is hidden by the shadow, and its lensed image sweeps over the top of the ring instead. Hot spots flicker each lap from Doppler beaming: bright and blue on the approaching (left) side, dim and red on the receding side, like the flares seen around Sgr A*. There are no jets: real black holes do launch them, but Gargantua is a quiet, low-accretion black hole without one.

From 24 hours after your last active day, the disk slowly cools until it is a dim red at 7 days; any new event heats it right back up. A streak of consecutive active days makes it spin faster, up to 1.6x at 14 days, and spins up the hole itself (spin 0.75 at 14 days): the shadow shifts right and flattens on the approaching side, and the disk's inner edge moves closer. The shadow's edges match a real Kerr black hole; its shape in between is approximated. Each new contribution today sends in a speck of light that circles the disk two or three times over about a minute, spiraling in until it fades at the inner edge. At startup, today's count so far plays once (up to 24 specks at a time), and specks that arrive while windows cover every monitor wait until the desktop is visible again. Background starlight is lensed with the same light paths as the disk, stretching nearby stars into arcs and forming an Einstein ring.

Your last year of contributions crosses the screen like the real Milky Way, from the lower left (a year ago) to the upper right (today), passing right behind the black hole, so its lens wraps the band into an Einstein ring around the shadow with a flipped image inside it (`--no-einstein` for the old look). One spot per day: the older six months run from the lower left up to the black hole and the recent six months from the hole to the upper right, so no day hides behind it, with weekdays across the band like GitHub's graph (Sunday on top, Saturday at the bottom); using the same levels as GitHub's graph, a day with no activity is a dark spot where the band's light is dimmed, level 1 is a faint dust cloud in the band's own color that merges with neighboring days into a smooth background glow, and levels 2–4 are stars growing from dim to bright clusters. The band's glow is not pre-drawn: it blooms only around level 2+ days (faint at 2, weak at 3, strong at 4), so the Milky Way shines only where your activity runs, warmer around your busiest stretch; a faint, narrow core in your language colors sits right behind the hole (like Sgr A* at the center of our galaxy) and its lensed light wraps around the hole as a thin ring, and busy weeks add red hydrogen clouds and nebulae in your language colors. Stars cool to a dim red with the disk when you rest. `--flat-band` brings back the thin band above the taskbar. Events show up there too: commits fall into today's star as a meteor shower, a merged PR sets off a supernova and a blooming nebula, a release sends a comet across the band, and a new repo forms a ringed planet. Between events, grass stars glint now and then (busier days more often and brighter) and today's star slowly breathes. The still parts are drawn only when your GitHub values change, and the band is not redrawn while nothing moves, so it adds almost no load. Details in [wallpaper_cpp/README.md](wallpaper_cpp/README.md).

The Windows wallpaper is a single `blackhole.exe` (C++ / Direct3D 11, GPU-rendered, about 3.7% of one CPU core). No Python or Visual Studio needed: download it from the [`wallpaper` release](../../releases/tag/wallpaper). On a fork, run the `wallpaper exe` workflow once from the Actions tab to get your own release.

```powershell
gh auth login                                # private repos/contributions count too
.\blackhole.exe                              # quit with Ctrl+Alt+Q
.\wallpaper_cpp\tools\set_startup.ps1        # start at login (put the exe in wallpaper_cpp\bin first)
```

Test options: `.\blackhole.exe --window --lang Python:3,Kotlin:2 --contrib 40`, `--demo` (fake commits, merges and releases every few seconds), `--streak 10`, `--today 8`, `--idle 168` (fully cooled). More in [wallpaper_cpp/README.md](wallpaper_cpp/README.md).

## Linux live wallpaper (Ubuntu 24.04 GNOME)

GNOME on Wayland doesn't let apps sit behind the desktop icons, so the Windows approach doesn't work there. `blackhole_linux` (C++, in `wallpaper_cpp/linux`) does it another way. It renders with the same OpenGL ES renderer as the profile images, headless through EGL (GPU if present, otherwise Mesa on the CPU), and needs no Python.

- `./build_linux/blackhole_linux` draws one still at your monitor resolution and sets it as the GNOME background.
- `./build_linux/blackhole_linux --video` renders a seamless 12-second loop (WebM/VP9, encoded with GStreamer, no ffmpeg) and sets it as the video of the [Hanabi](https://github.com/jeffshee/gnome-ext-hanabi) live wallpaper extension. Use Hanabi's `gnome-46` branch on Ubuntu 24.04.
- Add `--loop` to re-check GitHub every 15 minutes. With `--video` the loop is only re-rendered when language, size, streak or cooling changes (about 22 s at 1080p on 4 CPU cores).
- With a logged-in `gh` it reads your data directly (private contributions, streak, idle time). Without `gh` it reads `status.json` from the `output` branch.
- `--restore` puts your original background back. `--out a.png` / `--out a.webm` only writes the file.

```bash
sudo apt install cmake ninja-build g++ libegl-dev libgles-dev libegl-mesa0 libcurl4-openssl-dev zlib1g-dev \
                 gstreamer1.0-tools gstreamer1.0-plugins-good libgtk-4-media-gstreamer
cmake -S wallpaper_cpp/linux -B build_linux -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build_linux
./build_linux/blackhole_linux --video
gnome-extensions enable hanabi-extension@jeffshee.github.io   # on Wayland, log out and back in first
```

See [section 6.1 of the Korean README](README.md#61-리눅스-우분투-2404-gnome) for installing Hanabi without meson and a systemd user service for auto-refresh. Activity effects (commits, merges, releases, today's light) are Windows-only.

The old Python version (`blackhole_linux.py`) has been removed. The C++ build uses the same options, files and wallpaper backup, so switching only means changing the systemd service's `ExecStart`.

## Local preview

The C++ program `blackhole_profile` does the GitHub lookup, the drawing and the GIF/WebP encoding. Build it with the packages above plus `libwebp-dev`. If any step fails, nothing is written and it exits with code 1.

```bash
sudo apt install libwebp-dev
cmake -S wallpaper_cpp/linux -B build_linux -G Ninja && cmake --build build_linux --target blackhole_profile
build_linux/blackhole_profile --lang Python:3,Kotlin:2 --contrib 40 --out dist/blackhole.gif
build_linux/blackhole_profile --login <you> --out dist/blackhole.gif   # real data, needs gh CLI
build_linux/blackhole_profile --out dist/blackhole.gif --galaxy-out dist/blackhole_galaxy.gif   # both versions
```

Other options: `--width 840 --height 300` (GIF size), `--fps 12 --seconds 5`, `--band-height 84`, `--no-einstein`, `--webp-scale 2` (the WebP is drawn at 2x, the GIF is downscaled).

## Files

| File | Role |
| --- | --- |
| `wallpaper_cpp/` | Windows live wallpaper (C++ / Direct3D 11) |
| `wallpaper_cpp/linux/` | Linux (GNOME) wallpaper `blackhole_linux` (still or a looping video for Hanabi) and the profile program `blackhole_profile` (GitHub lookup + frames + GIF/WebP/`status.json`, C++ / OpenGL ES) |
| `.github/workflows/profile.yml` | Regenerates everything every 6 hours into the `output` branch |
| `.github/workflows/wallpaper_exe.yml` | Builds `blackhole.exe` into the `wallpaper` release |

## Limitations

- Activity effects, cooling and spin speed are wallpaper-only; the profile GIF doesn't have them. Effects show up to a minute after you push.
- The light bending is computed, but the disk's streaks, brightness and colors and the spinning black hole's shape are artistic. See [The physics](#the-physics-whats-computed-and-what-isnt) for which is which.
- Contributions follow GitHub's own counting rules (e.g. commits outside the default branch or in forks may not count).
- The `.gif` uses 256 colors, so soft glows may show slight banding (the `.webp` doesn't). GitHub's image cache can delay updates by a few minutes.
- The wallpaper only stops on `Ctrl + Alt + Q`. If Explorer or a Windows update recreates the desktop window, monitors or resolution change, or drawing throws an error, it reattaches a few seconds later (it gives up after 5 errors within 10 minutes). Every restart, with the error if there was one, is logged to `%LOCALAPPDATA%\github_blackhole\blackhole_cpp.log`.
- GitHub disables scheduled workflows in public repos after 60 days without activity. If you get the email, re-enable it in the Actions tab.
