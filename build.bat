@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

set /p VERSION_STRING=<VER.txt
set VER_CORE=!VERSION_STRING:v=!
for /f "tokens=1-3 delims=." %%a in ("!VER_CORE!") do (
    set VER_MAJOR=%%a
    set VER_MINOR=%%b
    set VER_PATCH=%%c
)

set WARNING_FLAGS=-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wformat=2 -Wdouble-promotion -Wconversion -Wlogical-op -Wstrict-prototypes -Wno-unused-parameter

set NONINTERACTIVE=
set choice=
if /i "%~1"=="debug" set choice=1
if /i "%~1"=="release" set choice=2
if /i "%~1"=="test" set choice=3
if defined choice (
    set NONINTERACTIVE=1
    goto dispatch
)

:menu
echo ========================================
echo MonPeek MSYS2 Build
echo ========================================
echo 1. Debug Build   (Warnings, Symbols, No Opt)
echo 2. Release Build (Warnings, Optimized, Stripped)
echo 3. Run Tests
echo 4. Exit
echo.

set /p choice="Select build mode (1, 2, 3, or 4): "

:dispatch
if "%choice%"=="1" (
    set FLAGS=%WARNING_FLAGS% -g -O0 -DDEBUG
    set MODE=Debug
) else if "%choice%"=="2" (
    set FLAGS=%WARNING_FLAGS% -O3 -flto=auto -s -DNDEBUG
    set MODE=Release
) else if "%choice%"=="3" (
    goto run_tests
) else if "%choice%"=="4" (
    echo Exiting...
    exit /b 0
) else (
    echo [Error] Invalid choice.
    goto menu
)

echo.
echo Closing existing monpeek instance if running...
taskkill /f /im monpeek.exe >nul 2>&1

echo Building monpeek [%MODE%] [Version !VERSION_STRING!] using GCC...
windres src\monpeek.rc -O coff -o monpeek_res.o -DMP_RC_VER_MAJOR=!VER_MAJOR! -DMP_RC_VER_MINOR=!VER_MINOR! -DMP_RC_VER_PATCH=!VER_PATCH! -DMP_RC_VER_MINOR_STR=!VER_MINOR! -DMP_RC_VER_PATCH_STR=!VER_PATCH!
gcc src\monpeek.c src\monpeek_calc.c src\monpeek_util.c src\monpeek_render.c src\monpeek_help.c src\monpeek_notice.c monpeek_res.o -o monpeek.exe %FLAGS% -mwindows -municode -static -Wl,--nxcompat -Wl,--dynamicbase -Wl,--high-entropy-va -lgdi32 -luser32
set BUILD_RESULT=%errorlevel%
if exist monpeek_res.o del monpeek_res.o

if %BUILD_RESULT% equ 0 (
    echo.
    echo [Success] monpeek.exe [%MODE%] has been created!
    if not defined NONINTERACTIVE (
        echo Starting monpeek...
        start monpeek.exe
    )
) else (
    echo.
    echo [Error] Build failed. Make sure GCC is in your PATH ^(MSYS2 MinGW64^).
)

if defined NONINTERACTIVE exit /b %BUILD_RESULT%
pause
goto menu

:run_tests
echo.
echo Running Tests in tests\ directory...
if not exist build\tests mkdir build\tests
set TEST_FAILED=0
for %%f in (tests\*.c) do (
    echo Compiling %%f...
    gcc -I. %%f -o build\tests\%%~nf.exe %WARNING_FLAGS%
    if !errorlevel! neq 0 (
        echo [Error] Failed to compile %%f
        set TEST_FAILED=1
    ) else (
        echo Running build\tests\%%~nf.exe...
        build\tests\%%~nf.exe
        if !errorlevel! neq 0 (
            echo [Failed] %%f returned !errorlevel!
            set TEST_FAILED=1
        ) else (
            echo [Passed] %%f
        )
    )
)
if !TEST_FAILED! equ 0 (
    echo.
    echo [All Tests Passed]
) else (
    echo.
    echo [Some Tests Failed]
)
if defined NONINTERACTIVE exit /b !TEST_FAILED!
pause
goto menu
