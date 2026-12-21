# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/).

## [v0.1.0] - 2026-12-21

### Added
- Initial standalone split from RubraBox's Monitor Monitoring Tool (`monmon.exe`) and in-app monitor preview window as **MonPeek** (`monpeek.exe`), in the Windows tools category.
- Ordinary window (`WS_OVERLAPPEDWINDOW`) with minimize, maximize/restore, close, taskbar button, and Alt-Tab entry.
- Aspect-ratio lock on every restored resize (`WM_SIZING`, `WM_WINDOWPOSCHANGING` including `Win + Arrow` snap, monitor switching, and DPI changes), letterboxed in black when maximized.
- Live DPI-scaled pointer crosshair (red default; green left button, blue right button, yellow middle button) and adaptive refresh cadence (10/5/1/0 fps).
- Click-through forwarding to the same physical coordinate on another monitor without stealing focus (`MA_NOACTIVATE`); no-op when the window sits on the shown monitor.
- Title bar right-click menu (`Shift + F10` / menu key) with monitor radio list, **Always on Top** toggle, and **Exit**.
- Plain INI persistence in `%USERPROFILE%\.monpeek\monpeek.ini` (fallback beside `monpeek.exe`).
- Independent `mp_` identifiers, `PerMonitorV2` DPI awareness, and dedicated slate-teal monitor/crosshair icon (`src/monpeek.ico`, `docs/assets/icon.svg`).
