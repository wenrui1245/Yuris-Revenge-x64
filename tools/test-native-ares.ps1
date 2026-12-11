# Native Ares regressions against the full game's compiled entry points.
# Compatible with Windows PowerShell 5.1. No game or game assets are launched.
[CmdletBinding()]
param(
    [string]$BuildDir = 'build/v145-x64',
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo')]
    [string]$Configuration = 'RelWithDebInfo',
    [switch]$SkipBuild
)
$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
if (-not [IO.Path]::IsPathRooted($BuildDir)) { $BuildDir = Join-Path $repoRoot $BuildDir }
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio Installer/vswhere.exe is required.' }
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsRoot) { throw 'No Visual Studio C++ toolset was found.' }
$devCmd = Join-Path $vsRoot 'Common7/Tools/VsDevCmd.bat'
$cmake = Join-Path $vsRoot 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe'
if (-not $SkipBuild) {
    & $cmake --build $BuildDir --config $Configuration --target yr_game_x64 --parallel
    if ($LASTEXITCODE -ne 0) { throw 'Native game build failed.' }
}
$cache = Get-Content -LiteralPath (Join-Path $BuildDir 'CMakeCache.txt')
$ffmpegLine = $cache | Where-Object { $_ -match '^FFmpeg_ROOT:[^=]+=' } | Select-Object -First 1
if (-not $ffmpegLine) { throw 'Configure this build with FFmpeg_ROOT first.' }
$ffmpegRoot = ($ffmpegLine -split '=', 2)[1]
$objectsDir = Join-Path $BuildDir "modern/game/yr_game_x64.dir/$Configuration"
$gameObjects = @(Get-ChildItem -LiteralPath $objectsDir -Recurse -Filter '*.obj' | Sort-Object FullName)
if ($gameObjects.Count -lt 100) { throw 'Full native game objects were not found. Build yr_game_x64 first.' }
$core = Join-Path $BuildDir "$Configuration/yr_modern_core.lib"
if (-not (Test-Path -LiteralPath $core)) { throw "Missing $core" }
$outputDir = Join-Path $BuildDir 'native-ares-check'
[IO.Directory]::CreateDirectory($outputDir) | Out-Null
$testSource = Join-Path $repoRoot 'modern/game/native_ares_check.cpp'
$testObject = Join-Path $outputDir 'native_ares_check.obj'
$testExe = Join-Path $outputDir 'native_ares_check.exe'
$responseFile = Join-Path $outputDir 'native_ares_check.rsp'
$batchFile = Join-Path $outputDir 'run_native_ares_check.cmd'
$headers = Join-Path $BuildDir 'legacy-headers'
$modern = Join-Path $repoRoot 'modern'
$response = @('/NOLOGO /DEBUG /SUBSYSTEM:CONSOLE', "/OUT:`"$testExe`"", "`"$testObject`"", "`"$core`"", "/LIBPATH:`"$ffmpegRoot/lib`"")
$response += $gameObjects | ForEach-Object { '"' + $_.FullName + '"' }
$response += 'kernel32.lib user32.lib gdi32.lib winmm.lib ole32.lib oleaut32.lib uuid.lib comsuppw.lib comctl32.lib shell32.lib advapi32.lib version.lib ws2_32.lib wsock32.lib ddraw.lib dxguid.lib dsound.lib imm32.lib xaudio2.lib avformat.lib avcodec.lib avutil.lib swscale.lib dbghelp.lib'
[IO.File]::WriteAllLines($responseFile, [string[]]$response, (New-Object Text.UTF8Encoding($false)))
$batch = @(
    '@echo off',
    "call `"$devCmd`" -no_logo -arch=x64 -host_arch=x64",
    'if errorlevel 1 exit /b %errorlevel%',
    "cl /nologo /c /O2 /EHsc /MD /std:c++20 /Zc:strictStrings- /DNDEBUG /DWIN32 /DYR_MODERN_BUILD /DNO_BLOWFISH_DLL /I`"$headers`" /I`"$modern`" /Fo`"$testObject`" `"$testSource`"",
    'if errorlevel 1 exit /b %errorlevel%',
    "link @`"$responseFile`"",
    'exit /b %errorlevel%'
)
[IO.File]::WriteAllLines($batchFile, [string[]]$batch, [Text.Encoding]::Default)
& $env:ComSpec /d /c "`"$batchFile`""
if ($LASTEXITCODE -ne 0) { throw 'Native Ares regression executable failed to compile/link.' }
$previousPath = $env:Path
try {
    $env:Path = (Join-Path $ffmpegRoot 'bin') + ';' + $previousPath
    & $testExe
    if ($LASTEXITCODE -ne 0) { throw "Native Ares regressions failed ($LASTEXITCODE)." }
} finally {
    $env:Path = $previousPath
}
