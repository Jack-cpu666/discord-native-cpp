@echo off
setlocal enabledelayedexpansion

REM Auto-detect Visual Studio 2022 (BuildTools, Community, Professional, or Enterprise)
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        if exist "%%i\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=%%i\VC\Auxiliary\Build\vcvarsall.bat"
    )
)
if not defined VCVARS (
    for %%p in (
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat"
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvarsall.bat"
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
    ) do (
        if exist %%p set "VCVARS=%%~p"
    )
)
if not defined VCVARS (
    echo ERROR: Visual Studio 2022 C++ Build Tools ^(vcvarsall.bat^) not found.
    echo Install Visual Studio 2022 Build Tools with the "Desktop development with C++" workload.
    exit /b 1
)

set "ROOT=%~dp0.."
set "OUT=%ROOT%\build\out"
set "OBJ64=%ROOT%\build\obj64"
set "OBJ86=%ROOT%\build\obj86"

if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OBJ64%" mkdir "%OBJ64%"
if not exist "%OBJ86%" mkdir "%OBJ86%"

echo ============================================================
echo [1/2] Building x64 targets (5 DLLs + 7 EXEs)...
echo ============================================================
call "%VCVARS%" x64 >nul || exit /b 1

set "FLAGS=/nologo /std:c++20 /O2 /EHsc /MT /W3 /DUNICODE /D_UNICODE /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fo"%OBJ64%\\""

echo --- Building discord_wer.dll (x64) ---
cl %FLAGS% /LD "%ROOT%\src\discord_wer\discord_wer.cpp" /link /DEF:"%ROOT%\src\discord_wer\discord_wer.def" /OUT:"%OUT%\discord_wer.dll" /IMPLIB:"%OBJ64%\discord_wer.lib" || exit /b 1

echo --- Building discord_aegis_x64.dll (x64) ---
cl %FLAGS% /LD "%ROOT%\src\discord_aegis\discord_aegis.cpp" /link /DEF:"%ROOT%\src\discord_aegis\discord_aegis_x64.def" /OUT:"%OUT%\discord_aegis_x64.dll" /IMPLIB:"%OBJ64%\discord_aegis_x64.lib" || exit /b 1

echo --- Building discord_overlay_sdk_x64.dll (x64) ---
cl %FLAGS% /LD "%ROOT%\src\discord_overlay_sdk\discord_overlay_sdk.cpp" /link /DEF:"%ROOT%\src\discord_overlay_sdk\discord_overlay_sdk_x64.def" /OUT:"%OUT%\discord_overlay_sdk_x64.dll" /IMPLIB:"%OBJ64%\discord_overlay_sdk_x64.lib" || exit /b 1

echo --- Building DiscordHook64.dll (x64) ---
cl %FLAGS% /LD "%ROOT%\src\discord_hook\discord_hook.cpp" /link /DEF:"%ROOT%\src\discord_hook\DiscordHook64.def" /OUT:"%OUT%\DiscordHook64.dll" /IMPLIB:"%OBJ64%\DiscordHook64.lib" || exit /b 1

echo --- Building discord_game_sdk_x64.dll (x64) ---
cl %FLAGS% /LD "%ROOT%\src\discord_game_sdk\discord_game_sdk.cpp" /link /DEF:"%ROOT%\src\discord_game_sdk\discord_game_sdk_x64.def" /OUT:"%OUT%\discord_game_sdk_x64.dll" /IMPLIB:"%OBJ64%\discord_game_sdk_x64.lib" || exit /b 1

echo --- Building DiscordHookHelper64.exe (x64, GUI) ---
cl %FLAGS% "%ROOT%\src\helpers\discord_hook_helper\discord_hook_helper.cpp" /link /SUBSYSTEM:WINDOWS /OUT:"%OUT%\DiscordHookHelper64.exe" || exit /b 1

echo --- Building audio_effects_helper.exe (x64, CUI) ---
cl %FLAGS% "%ROOT%\src\helpers\audio_effects_helper\audio_effects_helper.cpp" /link /SUBSYSTEM:CONSOLE /OUT:"%OUT%\audio_effects_helper.exe" || exit /b 1

echo --- Building gpu_encoder_helper.exe (x64, CUI) ---
cl %FLAGS% "%ROOT%\src\helpers\gpu_encoder_helper\gpu_encoder_helper.cpp" /link /SUBSYSTEM:CONSOLE /OUT:"%OUT%\gpu_encoder_helper.exe" || exit /b 1

echo --- Building DiscordSystemHelper.exe (x64, GUI) ---
cl %FLAGS% "%ROOT%\src\helpers\discord_system_helper\discord_system_helper.cpp" /link /SUBSYSTEM:WINDOWS /OUT:"%OUT%\DiscordSystemHelper.exe" || exit /b 1

echo --- Building updater_bootstrap.exe (x64, GUI) ---
cl %FLAGS% "%ROOT%\src\helpers\updater_bootstrap\updater_bootstrap.cpp" /link /SUBSYSTEM:WINDOWS /OUT:"%OUT%\updater_bootstrap.exe" || exit /b 1

echo --- Building updater_launcher.exe (x64, GUI) ---
cl %FLAGS% "%ROOT%\src\helpers\updater_launcher\updater_launcher.cpp" /link /SUBSYSTEM:WINDOWS /OUT:"%OUT%\updater_launcher.exe" || exit /b 1

echo --- Building Discord.exe (x64, GUI, Direct2D + DirectWrite + WIC + WinHTTP + WASAPI + SAPI) ---
rc /nologo /fo "%OBJ64%\discord.res" "%ROOT%\src\discord_app\res\discord.rc" || exit /b 1
cl %FLAGS% "%ROOT%\src\discord_app\main.cpp" "%ROOT%\src\discord_app\discord_api.cpp" "%ROOT%\src\discord_app\discord_gateway.cpp" "%ROOT%\src\discord_app\voice_engine.cpp" "%ROOT%\src\discord_app\image_cache.cpp" "%ROOT%\src\discord_app\remote_auth.cpp" "%ROOT%\src\discord_app\ui_renderer.cpp" "%ROOT%\src\discord_app\settings_renderer.cpp" "%ROOT%\src\discord_app\customization_renderer.cpp" "%OBJ64%\discord.res" /link /SUBSYSTEM:WINDOWS /OUT:"%OUT%\Discord.exe" || exit /b 1

endlocal
setlocal enabledelayedexpansion
set "VCVARS="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
        if exist "%%i\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARS=%%i\VC\Auxiliary\Build\vcvarsall.bat"
    )
)
if not defined VCVARS (
    for %%p in (
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat"
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat"
        "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvarsall.bat"
        "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvarsall.bat"
    ) do (
        if exist %%p set "VCVARS=%%~p"
    )
)
set "ROOT=%~dp0.."
set "OUT=%ROOT%\build\out"
set "OBJ86=%ROOT%\build\obj86"

echo ============================================================
echo [2/2] Building x86 targets (4 DLLs + 1 EXE)...
echo ============================================================
call "%VCVARS%" x86 >nul || exit /b 1

set "FLAGS86=/nologo /std:c++20 /O2 /EHsc /MT /W3 /DUNICODE /D_UNICODE /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fo"%OBJ86%\\""

echo --- Building discord_aegis_x86.dll (x86) ---
cl %FLAGS86% /LD "%ROOT%\src\discord_aegis\discord_aegis.cpp" /link /DEF:"%ROOT%\src\discord_aegis\discord_aegis_x86.def" /OUT:"%OUT%\discord_aegis_x86.dll" /IMPLIB:"%OBJ86%\discord_aegis_x86.lib" || exit /b 1

echo --- Building discord_overlay_sdk_x86.dll (x86) ---
cl %FLAGS86% /LD "%ROOT%\src\discord_overlay_sdk\discord_overlay_sdk.cpp" /link /DEF:"%ROOT%\src\discord_overlay_sdk\discord_overlay_sdk_x86.def" /OUT:"%OUT%\discord_overlay_sdk_x86.dll" /IMPLIB:"%OBJ86%\discord_overlay_sdk_x86.lib" || exit /b 1

echo --- Building DiscordHook.dll (x86) ---
cl %FLAGS86% /LD "%ROOT%\src\discord_hook\discord_hook.cpp" /link /EXPORT:_dummy_debug_proc@12,@1 /OUT:"%OUT%\DiscordHook.dll" /IMPLIB:"%OBJ86%\DiscordHook.lib" || exit /b 1

echo --- Building discord_game_sdk_x86.dll (x86) ---
cl %FLAGS86% /LD "%ROOT%\src\discord_game_sdk\discord_game_sdk.cpp" /link /DEF:"%ROOT%\src\discord_game_sdk\discord_game_sdk_x86.def" /OUT:"%OUT%\discord_game_sdk_x86.dll" /IMPLIB:"%OBJ86%\discord_game_sdk_x86.lib" || exit /b 1

echo --- Building DiscordHookHelper.exe (x86, GUI) ---
cl %FLAGS86% "%ROOT%\src\helpers\discord_hook_helper\discord_hook_helper.cpp" /link /SUBSYSTEM:WINDOWS /OUT:"%OUT%\DiscordHookHelper.exe" || exit /b 1

echo ============================================================
echo ALL 17 BINARIES (9 DLLs + 8 EXEs) BUILT SUCCESSFULLY!
echo Output: %OUT%
echo ============================================================
exit /b 0
