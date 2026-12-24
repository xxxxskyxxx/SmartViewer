@echo off
rem Builds and runs the platform-independent tests (thumbnails, subtitles, 3D) with Visual Studio (MSVC).
rem Same tests as tests/run_tests.sh. Output: build\tests\
setlocal
set "ROOT=%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" ( echo vswhere.exe not found - install Visual Studio with the C++ workload & exit /b 1 )
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR ( echo Visual Studio C++ tools not found & exit /b 1 )
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1

set "OUT=%ROOT%\build\tests"
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%ROOT%\tests" || exit /b 1
set "CXX=cl /nologo /std:c++17 /utf-8 /O2 /MT /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /D_USE_MATH_DEFINES /Fo%OUT%\\"

if not exist "%OUT%\ufbx.obj" cl /nologo /c /O2 /MT /W0 /Fo"%OUT%\ufbx.obj" ..\third_party\ufbx\ufbx.c || exit /b 1
%CXX% /Fe"%OUT%\test_thumbnails.exe" test_thumbnails.cpp || exit /b 1
%CXX% /Fe"%OUT%\test_subtitles.exe" test_subtitles.cpp || exit /b 1
%CXX% /Fe"%OUT%\test_model.exe" test_model.cpp ..\src\model3d.cpp "%OUT%\ufbx.obj" || exit /b 1
%CXX% /DUNICODE /D_UNICODE /Fe"%OUT%\test_update.exe" test_update.cpp ..\src\json.cpp ..\src\update.cpp winhttp.lib advapi32.lib user32.lib || exit /b 1
rem render_model.cpp (optional model-to-PPM viewer) needs libpng and is not built here.

"%OUT%\test_thumbnails.exe" data\testvray.max || exit /b 1
"%OUT%\test_subtitles.exe" || exit /b 1
"%OUT%\test_model.exe" || exit /b 1
"%OUT%\test_update.exe" || exit /b 1
echo == ALL TESTS OK
