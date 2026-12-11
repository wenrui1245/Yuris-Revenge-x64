# SPDX-License-Identifier: GPL-3.0-or-later
# Run from an x64 Visual Studio developer shell after building yr_game_x64 (Release).
param(
    [Parameter(Mandatory)][string]$BuildDirectory,
    [string]$ObjectOverlay
)
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path -LiteralPath $BuildDirectory).Path
$output = Join-Path $build 'factory-production-check'
if ($ObjectOverlay) {
    $ObjectOverlay = (Resolve-Path -LiteralPath $ObjectOverlay).Path
    $output = Join-Path $ObjectOverlay 'factory-production-check'
}
$null = New-Item -ItemType Directory -Force -Path $output
$game = Join-Path $build 'modern/game/Release/gamemd_x64.exe'
if (!(Test-Path -LiteralPath $game)) { throw 'Build the full x64 game in Release first.' }

$fixture = Join-Path $output 'factory_production_check.obj'
& cl.exe /nologo /c /std:c++20 /O2 /EHsc /MD /DNDEBUG /DWIN32 /DYR_MODERN_BUILD /Zc:strictStrings- `
    "/I$build/legacy-headers" "/Fo$fixture" (Join-Path $PSScriptRoot 'factory_production_check.cpp')
if ($LASTEXITCODE) { throw 'Factory regression compilation failed.' }

$objects = Get-ChildItem -LiteralPath (Join-Path $build 'modern/game/yr_game_x64.dir/Release') -Recurse -File -Filter '*.obj'
$inputs = foreach ($object in $objects) {
    if ($ObjectOverlay -and $object.Name -in 'factory.obj', 'house.obj') {
        '"' + (Resolve-Path -LiteralPath (Join-Path $ObjectOverlay $object.Name)).Path + '"'
    } else {
        '"' + $object.FullName + '"'
    }
}
$libs = 'kernel32', 'user32', 'gdi32', 'winmm', 'ole32', 'oleaut32', 'uuid', 'comsuppw', 'comctl32',
    'shell32', 'advapi32', 'version', 'ws2_32', 'wsock32', 'ddraw', 'dxguid', 'dsound', 'imm32' |
    ForEach-Object { "$_.lib" }
$exe = Join-Path $output 'factory_production_check.exe'
$response = Join-Path $output 'link.rsp'
$argsForLink = @('/NOLOGO', '/MACHINE:X64', '/SUBSYSTEM:CONSOLE', '/INCREMENTAL:NO',
    ('/OUT:"' + $exe + '"'), ('"' + $fixture + '"')) + $inputs + @('"' + "$build/Release/yr_modern_core.lib" + '"') + $libs
[IO.File]::WriteAllLines($response, $argsForLink, [Text.Encoding]::Unicode)
& link.exe "@$response"
if ($LASTEXITCODE) { throw 'Factory regression link failed.' }
& $exe
if ($LASTEXITCODE) { throw 'Factory regression failed.' }
