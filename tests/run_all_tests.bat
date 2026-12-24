@echo off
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
if not defined VCVARS (
    echo ERROR: Visual Studio 2022 C++ Build Tools not found.
    exit /b 1
)

set "ROOT=%~dp0.."
if not exist "%ROOT%\build\obj64" mkdir "%ROOT%\build\obj64"
if not exist "%ROOT%\build\obj86" mkdir "%ROOT%\build\obj86"

call "%VCVARS%" x64 >nul || exit /b 1

echo [1/4] Running settings_proto_test (protobuf, guild order, permissions, Op 14, customization, messages)...
cl /nologo /std:c++20 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /I"%ROOT%\src\discord_app" "%ROOT%\tests\settings_proto_test.cpp" "%ROOT%\src\discord_app\discord_gateway.cpp" "%ROOT%\src\discord_app\discord_api.cpp" winhttp.lib crypt32.lib /Fe:"%ROOT%\build\settings_proto_test.exe" /Fo:"%ROOT%\build\obj64\\" || exit /b 1
"%ROOT%\build\settings_proto_test.exe" || exit /b 1

echo [2/4] Running new_msg_dedup_test (recipient ID deduplication)...
cl /nologo /std:c++20 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /I"%ROOT%\src\discord_app" "%ROOT%\tests\new_msg_dedup_test.cpp" /Fe:"%ROOT%\build\new_msg_dedup_test.exe" /Fo:"%ROOT%\build\obj64\\" || exit /b 1
"%ROOT%\build\new_msg_dedup_test.exe" || exit /b 1

echo [3/4] Running qr_verify_test (ISO/IEC 18004 QR code encoder)...
cl /nologo /std:c++20 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /I"%ROOT%\src\discord_app" "%ROOT%\tests\qr_verify_test.cpp" /Fe:"%ROOT%\build\qr_verify_test.exe" /Fo:"%ROOT%\build\obj64\\" || exit /b 1
"%ROOT%\build\qr_verify_test.exe" || exit /b 1

echo [4/4] Running standalone SDK/DLL smoke tests (x64 + x86)...
cl /nologo /std:c++20 /O2 /EHsc /MT /DNOMINMAX /Fo:"%ROOT%\build\obj64\\" "%ROOT%\tests\sdk_smoke_test.cpp" /link /OUT:"%ROOT%\build\sdk_smoke_test_x64.exe" || exit /b 1
pushd "%ROOT%"
"%ROOT%\build\sdk_smoke_test_x64.exe" || (popd & exit /b 1)
popd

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
call "%VCVARS%" x86 >nul || exit /b 1
cl /nologo /std:c++20 /O2 /EHsc /MT /DNOMINMAX /Fo:"%ROOT%\build\obj86\\" "%ROOT%\tests\sdk_smoke_test.cpp" /link /OUT:"%ROOT%\build\sdk_smoke_test_x86.exe" || exit /b 1
pushd "%ROOT%"
"%ROOT%\build\sdk_smoke_test_x86.exe" || (popd & exit /b 1)
popd

echo ============================================================
echo ALL STANDALONE TESTS PASSED!
echo ============================================================
exit /b 0
