# 도움말 그림을 실제 프로그램 화면에서 찍는다.
#   powershell -ExecutionPolicy Bypass -File tools\docshots\shots.ps1
# 먼저 python tools\docshots\make_samples.py build\docshots\samples 로 예제 파일을 만든다.
# 찍는 동안 모니터 전체를 바탕 그림으로 덮고(바탕화면이 찍히지 않게), 끝나면 %APPDATA%\SmartViewer 를 되돌린다.
param([string]$Only = '')
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$exe = Join-Path $root 'build\msvc\SmartViewer.exe'
$smp = Join-Path $root 'build\docshots\samples'
$out = Join-Path $root 'build\docshots\raw'
New-Item -ItemType Directory -Force $out | Out-Null
if (Get-Process SmartViewer -ErrorAction SilentlyContinue) { 'SmartViewer가 이미 실행 중입니다 - 닫고 다시 실행하세요'; exit 2 }

Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices; using System.Collections.Generic;
public class DS {
  public delegate bool EP(IntPtr h, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool EnumWindows(EP f, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  public static List<IntPtr> Find(uint pid) { var r = new List<IntPtr>(); EnumWindows((h,l)=>{ uint p; GetWindowThreadProcessId(h, out p); var s=new StringBuilder(64); GetClassName(h,s,64); if(p==pid && s.ToString()=="SmartViewerImageWnd" && IsWindowVisible(h)) r.Add(h); return true; }, IntPtr.Zero); return r; }
}
"@
[void][DS]::SetProcessDPIAware()

$ad = Join-Path $env:APPDATA 'SmartViewer'; $bk = Join-Path $root 'build\docshots\appdata_backup'
if (Test-Path $bk) { Remove-Item $bk -Recurse -Force }
if (Test-Path $ad) { Copy-Item $ad $bk -Recurse }

# 모든 모니터를 덮는 바탕 창
$vs = [Windows.Forms.SystemInformation]::VirtualScreen
$form = New-Object Windows.Forms.Form
$form.FormBorderStyle = 'None'; $form.StartPosition = 'Manual'; $form.ShowInTaskbar = $false
$form.Bounds = $vs; $form.BackgroundImage = [Drawing.Image]::FromFile((Join-Path $smp 'backdrop.png')); $form.BackgroundImageLayout = 'Tile'
$form.Show(); $form.Refresh()
function Pump($ms) { $t = [Environment]::TickCount + $ms; while ([Environment]::TickCount -lt $t) { [Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 30 } }

function Grab($wins, $name, $pad) {
  $l = 1e9; $t = 1e9; $r = -1e9; $b = -1e9
  foreach ($w in $wins) { $rc = New-Object DS+RECT; [void][DS]::GetWindowRect($w, [ref]$rc); $l = [Math]::Min($l, $rc.L); $t = [Math]::Min($t, $rc.T); $r = [Math]::Max($r, $rc.R); $b = [Math]::Max($b, $rc.B) }
  $scr = [Windows.Forms.Screen]::FromRectangle((New-Object Drawing.Rectangle $l, $t, ($r - $l), ($b - $t))).WorkingArea
  $l = [Math]::Max($scr.Left, $l - $pad); $t = [Math]::Max($scr.Top, $t - $pad); $r = [Math]::Min($scr.Right, $r + $pad); $b = [Math]::Min($scr.Bottom, $b + $pad)
  $bmp = New-Object Drawing.Bitmap ([int]($r - $l)), ([int]($b - $t)); $g = [Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen([int]$l, [int]$t, 0, 0, $bmp.Size); $g.Dispose()
  $bmp.Save((Join-Path $out "$name.png")); "$name : $($bmp.Width)x$($bmp.Height), windows=$($wins.Count)"; $bmp.Dispose()
}
function Key($w, $vk) { [void][DS]::PostMessage($w, 0x100, [IntPtr]$vk, [IntPtr]::Zero); Pump 3200 }
function Orbit($w, [int]$dx, [int]$dy) {   # 프로그램이 실제 커서 위치를 읽으므로 커서를 잠깐 옮긴다
  $rc = New-Object DS+RECT; [void][DS]::GetWindowRect($w, [ref]$rc)
  $cx = [int](($rc.L + $rc.R) / 2); $cy = [int](($rc.T + $rc.B) / 2); $old = [Windows.Forms.Cursor]::Position
  $lp = [IntPtr]((($cy - $rc.T) -shl 16) -bor ($cx - $rc.L))
  [void][DS]::SetCursorPos($cx, $cy); Pump 80; [void][DS]::PostMessage($w, 0x201, [IntPtr]1, $lp); Pump 120
  for ($i = 1; $i -le 8; $i++) { [void][DS]::SetCursorPos($cx + [int]($dx * $i / 8), $cy + [int]($dy * $i / 8)); [void][DS]::PostMessage($w, 0x200, [IntPtr]1, $lp); Pump 60 }
  [void][DS]::PostMessage($w, 0x202, [IntPtr]::Zero, $lp); Pump 200
  [Windows.Forms.Cursor]::Position = (New-Object Drawing.Point ($vs.Right - 5), ($vs.Top + 5)); Pump 900
  $script:oldCursor = $old
}
function Shot($name, $files, $pad, $steps) {
  if ($Only -and $name -notlike $Only) { return }
  $a = ($files | ForEach-Object { '"' + $_ + '"' }) -join ' '
  $p = Start-Process $exe -ArgumentList $a -PassThru
  $w = @(); for ($i = 0; $i -lt 60 -and $w.Count -lt $files.Count; $i++) { Pump 250; $w = [DS]::Find([uint32]$p.Id) }
  Pump 5500      # 정렬이 끝나고 안내 글이 사라질 때까지
  $w = [DS]::Find([uint32]$p.Id)
  if (-not $w.Count) { "$name : NO WINDOW" } else {
    Grab $w $name $pad
    if ($steps) { & $steps $w $name $pad }
  }
  & $exe /closeall
  for ($i = 0; $i -lt 30 -and -not $p.HasExited; $i++) { Pump 200 }
  if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force; "$name : had to kill" }
  Pump 400
}
function S($n) { Join-Path $smp $n }

$script:oldCursor = [Windows.Forms.Cursor]::Position
try {
  [Windows.Forms.Cursor]::Position = (New-Object Drawing.Point ($vs.Right - 5), ($vs.Top + 5))
  Shot 'multi' @((S '01_sunset.jpg'), (S '02_city.jpg'), (S '03_palette.png'), (S '04_plan.png'), (S '05_marble.jpg'), (S '06_waves.jpg'), (S '07_pattern.png'), (S '08_forest.jpg')) 70 $null
  Shot 'mixed' @((S '01_sunset.jpg'), (S 'table_scene.obj'), (Join-Path $root 'tests\data\testvray.max'), (S '04_plan.png'), (S 'torus_knot.stl'), (S 'logo_transparent.png'), (S '08_forest.jpg')) 70 $null
  Shot 'model' @((S 'table_scene.obj')) 50 {
    param($w, $name, $pad)
    Orbit $w[0] -130 18; Grab $w "${name}_orbit" $pad
    Key $w[0] 0x57; Grab $w "${name}_wire" $pad; Key $w[0] 0x57
    Key $w[0] 0x42; Grab $w "${name}_clear" $pad
  }
  Shot 'knot' @((S 'torus_knot.stl')) 50 { param($w, $name, $pad); Orbit $w[0] 100 30; Key $w[0] 0x42; Grab $w "${name}_clear" $pad }
  Shot 'max' @((Join-Path $root 'tests\data\testvray.max')) 50 $null
  Shot 'pdf' @((Get-ChildItem (Join-Path $root 'docs\*.pdf'))[0].FullName) 50 $null
  Shot 'logo' @((S 'logo_transparent.png')) 60 $null
} finally {
  Get-Process SmartViewer -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe } | Stop-Process -Force
  $form.Close(); $form.Dispose()
  [Windows.Forms.Cursor]::Position = $script:oldCursor
  if (Test-Path $bk) { Copy-Item (Join-Path $bk '*') $ad -Recurse -Force; Remove-Item $bk -Recurse -Force; 'appdata restored' }
}
