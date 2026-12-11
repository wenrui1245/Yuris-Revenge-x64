# Run from an x64 MSVC developer shell. Generated legacy headers remain read-only.
param(
    [Parameter(Mandatory)][string]$LegacyHeaders,
    [Parameter(Mandatory)][string]$OutputDirectory
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$headers = (Resolve-Path -LiteralPath $LegacyHeaders).Path
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$out = (Resolve-Path -LiteralPath $OutputDirectory).Path
$common = @('/nologo', '/c', '/MD', '/O2', '/Gy', '/Gw', '/std:c++20', '/EHsc',
    '/Zc:strictStrings-', '/DNDEBUG', '/DWIN32', '/DYR_MODERN_BUILD',
    '/D_CRT_SECURE_NO_WARNINGS', '/D_CRT_NONSTDC_NO_WARNINGS',
    "/I$repo/include", "/I$headers", "/I$headers/vqalib", "/I$out")
# Keep only the lifecycle implementation in the executable: unrelated WAV file
# constructors need the game filesystem. Compile audplay.cpp in full as well.
$production = [IO.File]::ReadAllText("$repo/src/wpaudio/audplay.cpp")
$begin = $production.IndexOf('struct AudioStreamer')
$end = $production.IndexOf('#define max(a, b)')
if ($begin -lt 0 -or $end -le $begin) { throw 'Missing private streamer declarations' }
$declarations = $production.Substring($begin, $end - $begin)
$defines = ([regex]::Matches($production, '(?m)^#define (AS_|STM_)[^\r\n]*') |
    ForEach-Object { $_.Value }) -join "`n"
$functions = foreach ($pattern in @(
    'static int recalcBuffering\(AudioStreamer \* as, TimeStamp buffering, AudioFormat \* format\)',
    'static int streamFill\(AudioStreamer \* as, TimeStamp amount\)',
    'static void streamStopChannel\(AudioStreamer \* as\)',
    'int AudioStreamerInit\(void\)',
    'static DWORD WINAPI streamerThread\(void \* data\)',
    'void AudioStreamerDeinit\(void\)',
    'AudioStreamer \* __fastcall AudioStreamerCreate\(AudioDevice \* dev, TimeStamp buffering\)',
    'static int __fastcall streamNextFrame\(AudioChannel \* channel\)',
    'static int __fastcall streamSampleDone\(AudioChannel \* channel\)',
    'static int __fastcall streamStop\(AudioChannel \* channel\)',
    'void __fastcall AudioStreamerDestroy\(AudioStreamer \* as\)'
)) {
    $function = [regex]::Match($production, "(?ms)^$pattern\s*\{.*?^\}").Value
    if (!$function) { throw "Missing production function: $pattern" }
    $function
}
$includes = @'
#include "always.h"
#include "wwfile.h"
#include "audplay.h"
namespace Game { bool IsReadingAudioFile; }
'@
[IO.File]::WriteAllText("$out/audio_streamer_lifecycle_under_test.h",
    $includes + "`n" + $defines + "`n" + $declarations + "`n" + ($functions -join "`n"))
& cl.exe @common "/Fo$out/audplay.obj" "$repo/src/wpaudio/audplay.cpp" *> "$out/audplay-build.log"
if ($LASTEXITCODE -ne 0) {
    Get-Content "$out/audplay-build.log"
    throw 'Production audplay.cpp compilation failed'
}
$objects = @()
foreach ($module in @('auddev', 'audchanl', 'audattr', 'audlevel', 'audlists', 'audsrc', 'audstrm')) {
    $object = Join-Path $out "$module.obj"
    & cl.exe @common "/Fo$object" "$repo/src/wpaudio/$module.cpp" *> "$out/$module-build.log"
    if ($LASTEXITCODE -ne 0) {
        Get-Content "$out/$module-build.log"
        throw "$module compilation failed"
    }
    $objects += $object
}
$object = Join-Path $out 'audio_streamer_lifecycle_check.obj'
& cl.exe @common "/Fo$object" "$PSScriptRoot/audio_streamer_lifecycle_check.cpp" *> "$out/check-build.log"
if ($LASTEXITCODE -ne 0) {
    Get-Content "$out/check-build.log"
    throw 'Fixture compilation failed'
}
$executable = Join-Path $out 'audio_streamer_lifecycle_check.exe'
& link.exe /NOLOGO /OPT:REF "/OUT:$executable" $object @objects *> "$out/check-link.log"
if ($LASTEXITCODE -ne 0) {
    Get-Content "$out/check-link.log"
    throw 'Fixture link failed'
}
& $executable
if ($LASTEXITCODE -ne 0) { throw "Fixture failed with exit $LASTEXITCODE" }
