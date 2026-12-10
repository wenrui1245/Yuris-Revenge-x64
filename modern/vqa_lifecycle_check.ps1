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
    'modern/vqa_lifecycle_check.cpp', 'src/ahandle.cpp', 'src/unvqtblc.cpp',
    'src/vqalib/task.cpp', 'src/vqalib/drawer.cpp', 'src/vqalib/loader.cpp',
    'src/vqalib/audio.cpp', 'src/vqalib/timer.cpp', 'src/vqalib/config.cpp',
    'src/vqalib/buffer_.cpp', 'src/vqalib/dstream.cpp', 'src/vqalib/unvq.cpp',
    'src/vqalib/unvqtran.cpp', 'modern/vqa_buffer_callbacks.cpp', 'modern/vqa_lcw.cpp',
    'modern/vqa_full_frame.cpp', 'modern/vqa_loop_cache.cpp',
    'modern/vqa_sos_codec.cpp', 'modern/vqa_zap_codec.cpp', 'modern/lcw_codec.cpp'
)
$sources = $sources | ForEach-Object { Join-Path $repo $_ }
Push-Location $out
try {
    & cl.exe /nologo /O2 /MD /EHsc /std:c++20 /Zc:strictStrings- /DNDEBUG /DWIN32 /DYR_MODERN_BUILD `
        /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_WARNINGS `
        "/I$headers" "/I$headers/vqalib" "/I$PSScriptRoot" @sources /Fe:vqa_lifecycle_check.exe `
        /link /MACHINE:X64 winmm.lib *> build.log
    if ($LASTEXITCODE -ne 0) {
        Get-Content build.log
        throw 'VQA lifecycle fixture build failed'
    }
    foreach ($scenario in @('play', 'loop', 'stop', 'open-failure', 'skip', 'replay', 'paused-replay', 'retry')) {
        & .\vqa_lifecycle_check.exe $scenario
        if ($LASTEXITCODE -ne 0) { throw "VQA fixture scenario $scenario failed ($LASTEXITCODE)" }
    }
} finally {
    Pop-Location
}
