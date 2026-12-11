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
$flags = @('/nologo', '/c', '/MD', '/O2', '/Ob2', '/EHsc', '/std:c++20', '/Zc:strictStrings-',
    '/D_MBCS', '/DWIN32', '/D_WINDOWS', '/DNDEBUG', '/DYR_MODERN_BUILD', '/DNO_BLOWFISH_DLL',
    '/D_CRT_SECURE_NO_WARNINGS', '/D_CRT_NONSTDC_NO_WARNINGS',
    "/I$headers", "/I$headers/vqalib", "/I$repo/src/resources", "/I$repo/modern")

& cl.exe @flags /Gy /Gw "/Fo$out/vox_queue_check.obj" "$PSScriptRoot/vox_queue_check.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Speech queue fixture compilation failed' }

& cl.exe @flags "/Fo$out/vox-production.obj" "$repo/src/vox.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Production vox.cpp compilation failed' }

& cl.exe @flags /Gy /Gw "/Fo$out/audlists.obj" "$repo/src/wpaudio/audlists.cpp"
if ($LASTEXITCODE -ne 0) { throw 'Speech queue list compilation failed' }

# Discard unused functions from the included production unit.
$executable = Join-Path $out 'vox_queue_check.exe'
& link.exe /NOLOGO /MACHINE:X64 /OPT:REF "/OUT:$executable" "$out/vox_queue_check.obj" "$out/audlists.obj"
if ($LASTEXITCODE -ne 0) { throw 'Speech queue fixture link failed' }

& $executable
if ($LASTEXITCODE -ne 0) { throw "Speech queue fixture failed with exit $LASTEXITCODE" }
