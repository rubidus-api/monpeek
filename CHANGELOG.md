# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/).

## [v0.3.1] - 2026-12-23

### Added
- A line above the preview that says what the pointer is doing: that a click moves it to the shown monitor, and, in amber once it is there, that the real pointer is on that monitor and which way to move the mouse to come back.

### Changed
- The released file name now carries the version, for example `monpeek-v0.3.1.exe`. Settings stay in `monpeek.ini` in the same folder, so a newer version put there keeps them.

## [v0.3.0] - 2026-12-23

### Added
- Help window, from Help in the title bar menu or `F1`: version, copyright, Copy and Open buttons for the homepage and GitHub, and short instructions in Korean or English.

### Changed
- The preview now captures and scales on the GPU (DXGI Desktop Duplication and Direct3D 11) at the display's refresh rate instead of at most 10 fps, so video on the shown monitor plays smoothly. Where GPU capture is unavailable it falls back to GDI at up to 30 fps.
- Capture and drawing run on their own thread, so a busy display no longer slows moving, resizing, or clicking the window.

## [v0.2.0] - 2026-12-22

### Added
- Bilingual GitHub Pages homepage and web user manual (`ko`/`en`), click-to-jump workflow diagrams, and Windows 11 screenshots.
- Pure C11 utility module (`src/monpeek_util.{h,c}`) for placement parsing, INI path construction, and menu label sanitization, with expanded host unit tests and ASan/UBSan (`make test-san`).
- Strict PE32+ release verification in `scripts/verify-release.sh` checking `DllCharacteristics` mitigations (`0x0160`) and the minimal 4-DLL import allowlist (`gdi32.dll`, `kernel32.dll`, `msvcrt.dll`, `user32.dll`).

### Changed
- Store `monpeek.ini` beside `monpeek.exe` (instead of `%USERPROFILE%\.monpeek\monpeek.ini`) for standalone portable use; disable INI reads/writes if the executable path cannot be resolved rather than falling back to `%WINDIR%`.
- Encapsulate all runtime state in a per-window `MpApp` struct owned via `GWLP_USERDATA` (`WM_NCCREATE`/`WM_NCDESTROY`) with cached crosshair/outline `HPEN` handles and single-snapshot `QueryDisplayConfig` enumeration.
- Save settings on `WM_ENDSESSION` in addition to `WM_DESTROY`.
- Clarify standalone EXE-only distribution (no installer or MSI) and projector click-to-jump workflow in README and documentation.

### Fixed
- Prevent unbalanced mouse button forwarding by tracking forwarded button state (`forwarded_buttons`), verifying `SetCursorPos` and post-move target monitor identity before `SendInput`, and checking `SendInput` return counts.
- Prevent signed 32-bit overflow in geometry calculations (`src/monpeek_calc.{h,c}`) by using `int32_t` coordinates with `int64_t`/`uint64_t` intermediate arithmetic and NULL pointer guards.
- Fix title-bar context menu edge cases: snapshot monitor device names at menu open to avoid TOCTOU mismatch, escape `&` and strip control characters in monitor names, handle keyboard `x == -1 && y == -1` positioning with `GetSystemMetricsForDpi`, and apply KB135788 `PostMessageW(hwnd, WM_NULL, 0, 0)`.
- Support long executable paths dynamically up to 32,768 `WCHAR`s for `monpeek.ini` path resolution.

### Security
- Call `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32)` at startup, enable explicit PE linker mitigations (`-Wl,--nxcompat -Wl,--dynamicbase -Wl,--high-entropy-va`), compile as `-std=c11 -Wstrict-prototypes`, and replace `wsprintfW` with bounded `swprintf`.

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
