<#
로그인할 때 블랙홀 배경화면을 자동으로 켜는 시작 프로그램 바로 가기를 정함
(시작 폴더의 '블랙홀 배경화면.lnk' 하나만 씀 → C++ 판과 Python 판이 같이 켜지는 일이 없음)

C++ 판은 wallpaper_cpp\bin\blackhole.exe (없으면 빌드 폴더의 것) 를
%LOCALAPPDATA%\Programs\github_blackhole\blackhole.exe 로 복사해 두고 그것을 켬
(빌드 폴더를 그대로 쓰면 다시 빌드할 때 켜져 있는 exe 와 부딪힘. 새로 빌드한 뒤엔 이 스크립트를 다시 돌리면 바뀜)

  .\set_startup.ps1            C++ 판 (blackhole.exe)
  .\set_startup.ps1 -Python    Python 판 (run_blackhole.bat) 으로 되돌림
  .\set_startup.ps1 -Off       자동 실행 끔 (바로 가기 지움)
#>
param([switch]$Python, [switch]$Off)

$startup = [Environment]::GetFolderPath('Startup')
$lnkPath = Join-Path $startup '블랙홀 배경화면.lnk'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent

if ($Off) {
    if (Test-Path $lnkPath) { Remove-Item $lnkPath; '자동 실행 끔' } else { '이미 꺼져 있음' }
    return
}

if ($Python) {
    $target = Join-Path $root 'run_blackhole.bat'
    $dir = $root
    $style = 7   # 최소화 (bat 창이 잠깐 보이지 않게)
} else {
    $src = Join-Path $root 'wallpaper_cpp\bin\blackhole.exe'
    if (-not (Test-Path $src)) { $src = Join-Path $env:LOCALAPPDATA 'github_blackhole\build_cpp\Release\blackhole.exe' }
    if (-not (Test-Path $src)) { "없음: $src (먼저 빌드)"; exit 1 }
    $dir = Join-Path $env:LOCALAPPDATA 'Programs\github_blackhole'
    $target = Join-Path $dir 'blackhole.exe'
    New-Item -ItemType Directory -Force $dir | Out-Null
    $running = Get-Process blackhole -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $target }
    if ($running) { '설치된 blackhole.exe 가 켜져 있어서 복사를 건너뜀 (Ctrl+Alt+Q 로 끈 뒤 다시 돌리면 새 것으로 바뀜)' }
    else { Copy-Item $src $target -Force; "복사: $src -> $target" }
    $style = 1
}
if (-not (Test-Path $target)) { "없음: $target (먼저 빌드)"; exit 1 }

$sh = New-Object -ComObject WScript.Shell
$l = $sh.CreateShortcut($lnkPath)
$l.TargetPath = $target
$l.Arguments = ''
$l.WorkingDirectory = $dir
$l.WindowStyle = $style
$l.Description = '블랙홀 움직이는 배경화면 (끄기: Ctrl+Alt+Q)'
$l.Save()

$c = $sh.CreateShortcut($lnkPath)
"자동 실행: $($c.TargetPath)"
"바로 가기: $lnkPath"
