[한국어](README.ko.md) | **English** — **MonPeek v0.3.1** — [Pages](https://rubidus-api.github.io/monpeek/) — [EXE(x64)](https://github.com/rubidus-api/monpeek/releases/download/v0.3.1/monpeek-v0.3.1.exe)

# MonPeek

<img src="docs/assets/icon.svg" alt="MonPeek icon" width="128" height="128" align="right"> A lightweight **Windows 11** live preview window built to view and control connected secondary displays (projectors, TVs, external monitors) while looking only at your main laptop or desktop screen. Written in pure C against the Win32 API with no external libraries, distributed exclusively as a single standalone `.exe`.

**v0.3.1** (2026-12-23) · **[Download monpeek-v0.3.1.exe (Windows 11 64-bit, 128 KB)](https://github.com/rubidus-api/monpeek/releases/download/v0.3.1/monpeek-v0.3.1.exe)** · [Docs (Pages)](https://rubidus-api.github.io/monpeek/en/) · [All releases](https://github.com/rubidus-api/monpeek/releases)

> MonPeek is distributed exclusively as a single standalone `.exe` (`monpeek.exe`) — no installer or MSI. Download and run it directly.

## Background

MonPeek was created so you can **easily control connected secondary monitors (projectors, TVs, external displays) while looking only at your main monitor**.

The primary scenario is an **auditorium or lecture hall**: you connect a laptop to a projector in extended mode to display PowerPoint slides or media, and instead of turning around to hunt for the cursor on the projector screen behind you, you keep looking at your laptop screen and steer the projector live through MonPeek's aspect-ratio-locked preview window.

MonPeek was split out of RubraBox (where it previously lived as the in-app monitor preview window and the Monitor Monitoring Tool, `monmon.exe`) so it can be used and developed on its own as a focused Windows tool.

## How Preview Click and Pointer Control Work

Clicks in MonPeek do not merely send a detached background click and leave your mouse behind.

- When you click inside a preview of another monitor (such as a projector or TV), **the real Windows mouse pointer immediately jumps to that exact position on the target monitor and clicks there**, without activating MonPeek (`MA_NOACTIVATE`) or stealing focus from your active window.
- **Even after the pointer jumps over, MonPeek continues drawing the live mouse pointer position as a crosshair inside the preview window.** As you keep moving your mouse right after clicking, it feels like you are moving and using the mouse pointer directly inside the preview window — letting you control PowerPoint slides, buttons, drags, and video playback on the projector smoothly.
- When MonPeek sits on the monitor it is showing, clicking inside the preview does nothing to avoid self-clicks.

> **Why it works this way (deliberate workaround):** Windows provides no direct way to mirror mouse movement inside a preview window onto another monitor simultaneously. Jumping the real cursor on click and continuously rendering its live position inside the preview is a practical workaround for that limitation, and it is essential for controlling content on a projector or secondary display while looking only at your laptop screen.

![Flow diagram showing preview click jumping the real cursor to the projector and returning live crosshair feedback](docs/assets/click-jump-en.png)

## Screenshots

Captured on a single-monitor Windows 11 environment (so MonPeek mirrors its own display inside the preview).

![MonPeek window on a single-monitor Windows 11 desktop showing the title-bar hint, live preview, and red crosshair](docs/assets/monpeek-window.png)

![Title bar right-click menu listing the monitor, Always on Top, Help, and Exit](docs/assets/monpeek-menu.png)

![MonPeek snapped left with Win + Left while preserving its aspect ratio and live red crosshair](docs/assets/monpeek-snap.png)

## Download and run

**[Download monpeek-v0.3.1.exe — v0.3.1, 128 KB](https://github.com/rubidus-api/monpeek/releases/download/v0.3.1/monpeek-v0.3.1.exe)** · [All releases](https://github.com/rubidus-api/monpeek/releases)

**MonPeek is distributed exclusively as a single standalone `.exe` (`monpeek.exe`) with no installer or MSI.** It runs directly on Windows 11 or later, 64-bit. The file is unsigned, so each release lists its SHA-256; verify it in PowerShell with `Get-FileHash .\monpeek-v0.3.1.exe -Algorithm SHA256`.

## Quick start

1. Connect a secondary monitor such as a projector or TV to your laptop (in extended display mode) and run `monpeek.exe`. It opens as a normal window showing the last monitor you chose, or the first monitor the window is not on.
2. Right-click the title bar (or press `Shift + F10` / the menu key) to pick the projector or monitor to show, toggle **Always on Top**, open **Help** (also `F1`), or **Exit**.
3. Click the spot you want to operate inside the preview to immediately jump the real mouse pointer to that position on the target monitor and click there. Keep steering the mouse while watching the live crosshair inside the preview to control PowerPoint or other windows; when done, move the mouse back to your main monitor as usual.

## Features

- **Ordinary window**: minimize, maximize/restore, close, taskbar button, and Alt-Tab entry.
- **Aspect-ratio lock**: restored window resizing keeps the shown monitor's shape across edge drags, `Win + Arrow` snapping, monitor switching, and DPI changes. Maximized, it fills the screen letterboxed in black.
- **Live crosshair pointer**: draws the cursor position as a DPI-scaled crosshair (red by default; green while the left button is held, blue for right, yellow for middle).
- **Click-to-jump pointer control**: clicking a preview of another monitor immediately moves the real pointer to the same physical pixel and clicks without activating MonPeek (`MA_NOACTIVATE`). Because the preview keeps showing the live crosshair, subsequent mouse movement feels like steering the pointer inside the preview window to control a projector or secondary screen. When MonPeek sits on the monitor it shows, clicks do nothing.
- **Pointer guide**: a line above the preview tells you that a click moves the pointer to the other monitor. While the pointer is there the line turns amber and says which way to move the mouse to come back.
- **Smooth live preview**: captures and scales on the GPU at the display's own refresh rate, drawing only when something changes. Falls back to GDI at up to 30 fps where GPU capture is unavailable. Drops to 15 fps on the monitor it is showing, 1 fps when completely covered, and stops when minimized.
- **Plain settings**: keeps the chosen monitor, placement, maximized state, and Always on Top in `monpeek.ini` beside `monpeek.exe`.
- **Minimal footprint**: links only `gdi32` and `user32` (other Windows components, such as Direct3D, are loaded at run time), PerMonitorV2 DPI aware, no installer, no background service, no network imports.

## What it does not do

- It does not record video, capture audio, or stream over a network.
- It does not install a service, run as administrator, or write to the registry.
- It does not replace Windows display settings (brightness, resolution, scaling, topology).

## Status

Initial standalone split from RubraBox. Builds warning-clean with MinGW-w64 GCC; geometry is covered by `tests/test_monpeek.c` on the host, and window behavior is checked automatically on a Windows 11 virtual machine. Clicks forwarded to a second monitor are checked there with two virtual monitors.

## Build

MinGW-w64 GCC and GNU `make`, nothing else:

```sh
make CROSS=x86_64-w64-mingw32- OUT=build-mingw release    # from Linux or macOS
make OUT=build-mingw test-host                            # host geometry unit test
build.bat release                                         # on Windows with MSYS2
```

## Copyright and license

MIT, see [LICENSE](LICENSE). Made by rubidus-api with AI assistance.
