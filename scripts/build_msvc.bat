@echo off
rem Builds SmartViewer.exe with Visual Studio (MSVC) on Windows - no MinGW needed.
rem Output: build\msvc\SmartViewer.exe (+ pdfium.dll next to it, so AI/PDF opens when you run it from there).
rem Usage: scripts\build_msvc.bat          (run from anywhere; a plain cmd/PowerShell is enough)
setlocal
set "ROOT=%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" ( echo vswhere.exe not found - install Visual Studio with the C++ workload & exit /b 1 )
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR ( echo Visual Studio C++ tools not found & exit /b 1 )
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul || exit /b 1

set "OUT=%ROOT%\build\msvc"
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%ROOT%\src" || exit /b 1

rc /nologo /fo "%OUT%\res.res" res.rc || exit /b 1
if not exist "%OUT%\ufbx.obj" cl /nologo /c /O2 /MT /W0 /Fo"%OUT%\ufbx.obj" ..\third_party\ufbx\ufbx.c || exit /b 1

cl /nologo /MP /std:c++17 /utf-8 /O2 /MT /EHsc /W3 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ^
  /Fo"%OUT%\\" /Fe"%OUT%\SmartViewer.exe" ^
  main.cpp image.cpp json.cpp dialog.cpp compress.cpp print.cpp thumb3d.cpp model3d.cpp subtitle.cpp video.cpp vector.cpp lang.cpp update.cpp ^
  "%OUT%\res.res" "%OUT%\ufbx.obj" ^
  /link /SUBSYSTEM:WINDOWS /MANIFEST:NO /OPT:REF /OPT:ICF ^
  ole32.lib oleaut32.lib uuid.lib windowscodecs.lib shlwapi.lib shell32.lib comdlg32.lib comctl32.lib gdi32.lib user32.lib ^
  mfuuid.lib d3d11.lib winmm.lib dwmapi.lib winspool.lib advapi32.lib urlmon.lib winhttp.lib || exit /b 1

copy /y "%ROOT%\third_party\pdfium\bin\pdfium.dll" "%OUT%\" >nul
echo == %OUT%\SmartViewer.exe
