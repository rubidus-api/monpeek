[한국어](README.ko.md) | **English** — **MonPeek v0.1.0** — [EXE(x64)](https://github.com/rubidus-api/monpeek/releases/download/v0.1.0/monpeek.exe)

# MonPeek

<img src="docs/assets/icon.svg" alt="MonPeek icon" width="128" height="128" align="right"> A lightweight live preview window for any monitor on **Windows 11**: one portable executable written in pure C against the Win32 API, with click-through remote pointer control, no installer, and no external libraries.

**v0.1.0** — built 2026-12-21

## Background

When you work across multiple monitors, a screen you are not facing still needs an occasional glance or click. MonPeek gives you a small, ordinary window that mirrors one chosen monitor live, keeps that monitor's exact aspect ratio, and lets you click right through the preview to drive the real pointer on the other screen.

MonPeek was split out of RubraBox (where it previously lived as the in-app monitor preview window and the Monitor Monitoring Tool, `monmon.exe`) so it can be used and developed on its own as a focused Windows tool.

## Download and install

**[Download monpeek.exe — v0.1.0, 70 KB](https://github.com/rubidus-api/monpeek/releases/latest/download/monpeek.exe)** · [All releases](https://github.com/rubidus-api/monpeek/releases)

Windows 11 or later, 64-bit. There is no installer: place `monpeek.exe` anywhere and run it. The file is unsigned, so each release lists its SHA-256; verify it in PowerShell with `Get-FileHash .\monpeek.exe -Algorithm SHA256`.

## Quick start

1. Run `monpeek.exe`. It opens as a normal window showing the last monitor you chose, or the first monitor the window is not on.
2. Right-click the title bar (or press `Shift + F10` / the menu key) to pick a monitor, toggle **Always on Top**, or **Exit**.
3. Click inside the preview to move the real pointer to the same place on that other monitor and click there without stealing focus from your active window.

## Features

- **Ordinary window**: minimize, maximize/restore, close, taskbar button, and Alt-Tab entry.
- **Aspect-ratio lock**: restored window resizing keeps the shown monitor's shape across edge drags, `Win + Arrow` snapping, monitor switching, and DPI changes. Maximized, it fills the screen letterboxed in black.
- **Live crosshair pointer**: draws the cursor position as a DPI-scaled crosshair (red by default; green while the left button is held, blue for right, yellow for middle).
- **Click-through forwarding**: clicks on another monitor's preview forward directly to the same physical pixel without activating MonPeek (`MA_NOACTIVATE`). When MonPeek sits on the monitor it shows, clicks do nothing.
- **Adaptive refresh rate**: 10 fps while the pointer is over the window, 5 fps while visible, 1 fps when completely covered, and 0 fps when minimized.
- **Plain settings**: keeps the chosen monitor, placement, maximized state, and Always on Top in `%USERPROFILE%\.monpeek\monpeek.ini` (falls back beside `monpeek.exe` when `USERPROFILE` is unavailable).
- **Minimal footprint**: links only `gdi32` and `user32`, PerMonitorV2 DPI aware, no installer, no background service, no network imports.

## What it does not do

- It does not record video, capture audio, or stream over a network.
- It does not install a service, run as administrator, or write to the registry.
- It does not replace Windows display settings (brightness, resolution, scaling, topology).

## Status

Initial standalone split from RubraBox. Builds warning-clean with MinGW-w64 GCC; geometry is covered by `tests/test_monpeek.c` on the host, and window behavior is checked automatically on a Windows 11 virtual machine. The test VM has a single virtual monitor, so forwarding clicks to a second monitor has not yet been verified automatically.

## Build

MinGW-w64 GCC and GNU `make`, nothing else:

```sh
make CROSS=x86_64-w64-mingw32- OUT=build-mingw release    # from Linux or macOS
make OUT=build-mingw test-host                            # host geometry unit test
build.bat release                                         # on Windows with MSYS2
```

## License

MIT, see [LICENSE](LICENSE). Made by rubidus-api with AI assistance.
