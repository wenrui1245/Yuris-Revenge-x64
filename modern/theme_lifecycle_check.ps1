# Run from an x64 MSVC developer shell with CMake's generated legacy headers.
param(
    [Parameter(Mandatory)][string]$LegacyHeaders,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$headers = (Resolve-Path -LiteralPath $LegacyHeaders).Path
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$out = (Resolve-Path -LiteralPath $OutputDirectory).Path
$sources = @(
    'modern/theme_lifecycle_check.cpp',
    'src/theme.cpp', 'src/ccfile.cpp', 'src/cdfile.cpp', 'src/rawfile.cpp',
    'src/bfiofile.cpp', 'src/buff.cpp', 'src/random.cpp',
    'src/wpaudio/audplay.cpp', 'src/wpaudio/auddev.cpp', 'src/wpaudio/audchanl.cpp',
    'src/wpaudio/audattr.cpp', 'src/wpaudio/audlevel.cpp', 'src/wpaudio/audlists.cpp',
    'src/wpaudio/audsrc.cpp', 'src/wpaudio/audstrm.cpp'
) | ForEach-Object { Join-Path $repo $_ }
Push-Location $out
try {
    & cl.exe /nologo /O2 /MD /Gy /Gw /EHsc /std:c++20 /Zc:strictStrings- /DNDEBUG /DWIN32 /DYR_MODERN_BUILD `
        /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_WARNINGS `
        "/I$headers" "/I$headers/vqalib" "/I$repo/modern" @sources /Fe:theme_lifecycle_check.exe `
        /link /MACHINE:X64 /OPT:REF *> theme-build.log
    if ($LASTEXITCODE -ne 0) {
        Get-Content theme-build.log -Tail 60
        throw 'Theme lifecycle fixture build failed'
    }
    foreach ($scenario in @('switch', 'restart-fading', 'stop-fading', 'missing-during-fade', 'reopen')) {
        & .\theme_lifecycle_check.exe $scenario
        if ($LASTEXITCODE -ne 0) { throw "Theme lifecycle scenario $scenario failed ($LASTEXITCODE)" }
    }
} finally {
    Pop-Location
}
