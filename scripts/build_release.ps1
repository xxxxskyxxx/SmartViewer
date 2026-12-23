# Windows release build: translations -> SmartViewer.exe (MSVC) -> installer (NSIS) -> dist\SmartViewer_<version>.zip
# Same steps as scripts/build_release.sh (Linux/MinGW). Needs: Visual Studio C++ tools, Python 3, NSIS 3.x.
# makensis is taken from PATH, or from tools\nsis\ (unzip the portable NSIS there; the folder is git-ignored).
#   powershell -ExecutionPolicy Bypass -File scripts\build_release.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$ver = [regex]::Match((Get-Content "$root\src\common.h" -Raw -Encoding UTF8), '#define APP_VERSION\s+L"([^"]+)"').Groups[1].Value
if (-not $ver) { throw 'APP_VERSION not found in src\common.h' }
"== Smart Viewer $ver"

$mk = (Get-Command makensis -ErrorAction SilentlyContinue).Source
if (-not $mk) { $mk = Get-ChildItem "$root\tools\nsis" -Recurse -Filter makensis.exe -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty FullName }
if (-not $mk) { throw 'makensis.exe not found (PATH or tools\nsis)' }

python "$root\tools\i18n\gen_lang.py"                      # fails if a string has no English
if ($LASTEXITCODE) { throw 'gen_lang.py failed' }
cmd /c "`"$root\scripts\build_msvc.bat`""
if ($LASTEXITCODE) { throw 'build_msvc.bat failed' }

# the installer script takes its files from installer\
$manual = Get-ChildItem "$root\docs\SmartViewer_*.pdf" | Select-Object -First 1
Copy-Item "$root\build\msvc\SmartViewer.exe", "$root\third_party\pdfium\bin\pdfium.dll", $manual.FullName "$root\installer\" -Force
Push-Location "$root\installer"
try { & $mk /V2 /INPUTCHARSET UTF8 SmartViewer.nsi; if ($LASTEXITCODE) { throw 'makensis failed' } } finally { Pop-Location }

$dist = "$root\dist\SmartViewer"
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }  # no installers of earlier versions in the zip
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item "$root\installer\SmartViewer_Setup_$ver.exe", $manual.FullName $dist -Force
$zip = "$root\dist\SmartViewer_$ver.zip"
if (Test-Path $zip) { Remove-Item $zip }
Compress-Archive -Path $dist -DestinationPath $zip
"== $zip"
Get-ChildItem $dist | Select-Object Length, Name
