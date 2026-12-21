**한국어** | [English](README.md) — **MonPeek v0.1.0** — [EXE(x64)](https://github.com/rubidus-api/monpeek/releases/download/v0.1.0/monpeek.exe)

# MonPeek (몬픽)

<img src="docs/assets/icon.svg" alt="MonPeek icon" width="128" height="128" align="right"> **윈도우 11**에서 원하는 모니터 화면을 실시간으로 띄우고, 미리보기를 클릭해 다른 모니터를 바로 조작할 수 있는 경량 단일 실행 파일 도구입니다. 순수 C와 Win32 API만으로 만들었으며 설치 과정도 외부 라이브러리도 없습니다.

**v0.1.0** — 빌드 2026-12-21

## 배경

모니터를 여러 대 쓸 때 정면으로 보지 않는 화면을 잠깐 확인하거나 눌러야 할 때가 있습니다. MonPeek은 고른 모니터 하나를 비율이 유지되는 보통 창으로 실시간 표시하고, 미리보기 안의 클릭을 다른 모니터의 실제 좌표로 그대로 전달합니다.

원래 RubraBox 안의 모니터 미리보기 창과 모니터 모니터링 도구(`monmon.exe`)였던 기능을, 단독으로 쓰고 발전시킬 수 있는 작은 Windows 도구로 독립시켰습니다.

## 내려받기와 설치

**[monpeek.exe 내려받기 — v0.1.0, 70 KB](https://github.com/rubidus-api/monpeek/releases/latest/download/monpeek.exe)** · [모든 릴리스](https://github.com/rubidus-api/monpeek/releases)

윈도우 11 이상, 64비트에서 돕니다. 설치 과정이 없으니 아무 곳에나 두고 실행하면 됩니다. 서명이 없는 파일이므로 릴리스마다 SHA-256을 함께 올리며, PowerShell에서 `Get-FileHash .\monpeek.exe -Algorithm SHA256`으로 확인할 수 있습니다.

## 빠르게 써 보기

1. `monpeek.exe`를 실행합니다. 마지막으로 본 모니터나, 창이 놓여 있지 않은 첫 모니터가 보통 창으로 열립니다.
2. 제목줄을 오른쪽 클릭(또는 `Shift + F10`, 메뉴 키)해 보여 줄 모니터를 고르거나 **Always on Top**, **Exit**를 누릅니다.
3. 다른 모니터의 미리보기 안을 클릭하면 작업 중인 창의 포커스를 빼앗지 않고 그 모니터의 같은 자리로 포인터가 옮겨 가 클릭합니다.

## 기능

- **보통 창**: 최소화, 최대화/복원, 닫기 버튼, 작업 표시줄 버튼, Alt-Tab 항목을 갖습니다.
- **비율 유지**: 테두리 드래그, `Win + 화살표` 스냅, 모니터 전환, DPI 변경 등 복원 상태의 모든 크기 변경에서 모니터 비율을 유지합니다. 최대화하면 검은 레터박스와 함께 화면을 채웁니다.
- **실시간 십자 포인터**: 커서 위치를 DPI 배율에 맞춘 십자로 그립니다(기본 빨강, 왼쪽 버튼 초록, 오른쪽 파랑, 가운데 노랑).
- **클릭 전달**: 다른 모니터를 보여 줄 때는 창을 활성화하지 않고(`MA_NOACTIVATE`) 같은 물리 좌표로 클릭을 전달합니다. 창이 있는 모니터 자신을 보여 줄 때는 아무 동작도 하지 않습니다.
- **적응형 새로 고침**: 포인터가 창 위면 초당 10장, 그냥 보이면 5장, 다른 창에 완전히 가려지면 1장, 최소화하면 그리지 않습니다.
- **단순한 설정 파일**: 선택한 모니터, 창 자리, 최대화 여부, 항상 위 상태를 `%USERPROFILE%\.monpeek\monpeek.ini`에 저장합니다(`USERPROFILE`이 없으면 실행 파일 옆).
- **가벼운 구조**: `gdi32`와 `user32`만 링크하고 PerMonitorV2 DPI를 지원하며, 설치·서비스·네트워크 기능이 없습니다.

## 하지 않는 것

- 영상 녹화, 소리 캡처, 네트워크 전송을 하지 않습니다.
- 서비스를 설치하거나 관리자로 실행하거나 레지스트리를 건드리지 않습니다.
- Windows 디스플레이 설정(밝기, 해상도, 배율, 화면 배치)은 바꾸지 않습니다.

## 상태

RubraBox에서 독립시킨 초기 판입니다. MinGW-w64 GCC에서 경고 없이 빌드되며, 기하 계산은 호스트 단위 테스트(`tests/test_monpeek.c`)로, 창 동작은 Windows 11 가상 머신에서 자동으로 확인합니다. 테스트 가상 머신에는 가상 모니터가 하나뿐이라 다른 모니터로 클릭을 전달하는 동작은 아직 자동 검증하지 못했습니다.

## 빌드

MinGW-w64 GCC와 GNU `make`만 있으면 됩니다.

```sh
make CROSS=x86_64-w64-mingw32- OUT=build-mingw release    # 리눅스나 macOS 에서
make OUT=build-mingw test-host                            # 호스트 기하 단위 테스트
build.bat release                                         # MSYS2 를 설치한 윈도우에서
```

## 라이선스

Copyright (c) 2026 rubidus-api.
MIT 라이선스입니다. [LICENSE](LICENSE)를 보세요. AI의 도움을 받아 만듭니다.
