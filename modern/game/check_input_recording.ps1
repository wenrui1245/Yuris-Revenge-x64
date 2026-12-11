# SPDX-License-Identifier: GPL-3.0-or-later
# Run from an x64 Visual Studio developer shell after configuring an x64 build.
param([Parameter(Mandatory)][string]$BuildDirectory)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
    throw 'Run this check from an x64 Visual Studio developer shell.'
}
$repo = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$headers = Join-Path (Resolve-Path -LiteralPath $BuildDirectory).Path 'legacy-headers'
if (!(Test-Path -LiteralPath (Join-Path $headers 'always.h'))) {
    throw 'Configure CMake in BuildDirectory to generate legacy-headers.'
}

$out = Join-Path (Resolve-Path -LiteralPath $BuildDirectory).Path 'input-recording-check'
$null = New-Item -ItemType Directory -Force -Path $out
$objects = foreach ($source in (Join-Path $PSScriptRoot 'input_recording_check.cpp'), (Join-Path $repo 'src/ipxaddr.cpp')) {
    $object = Join-Path $out ([IO.Path]::GetFileNameWithoutExtension($source) + '.obj')
    $flags = '/nologo', '/c', '/std:c++20', '/EHsc', '/Gy', '/DWIN32', '/DYR_MODERN_BUILD', '/DNDEBUG',
        '/D_CRT_SECURE_NO_WARNINGS', '/Zc:strictStrings-', "/I$headers", "/I$headers/vqalib", "/I$repo/modern"
    & cl.exe @flags "/Fo$object" $source | Out-Host
    if ($LASTEXITCODE) { throw "Failed to compile $source." }
    $object
}
$exe = Join-Path $out 'input_recording_check.exe'
& link.exe /NOLOGO /MACHINE:X64 /SUBSYSTEM:CONSOLE /INCREMENTAL:NO /OPT:REF "/OUT:$exe" @objects user32.lib
if ($LASTEXITCODE) { throw 'Failed to link the x64 input recording check.' }

# The working directory contains only generated fixtures, including session.ipb.
$fixture = Join-Path $out ([Guid]::NewGuid().ToString())
$null = New-Item -ItemType Directory -Path $fixture
$stdout = Join-Path $fixture 'stdout.log'
$stderr = Join-Path $fixture 'stderr.log'
$process = Start-Process -FilePath $exe -WorkingDirectory $fixture -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
if (!$process.WaitForExit(15000)) {
    $process.Kill()
    throw "Input recording check timed out. Fixture directory is $fixture."
}
Get-Content -LiteralPath $stdout, $stderr
if ($process.ExitCode) { throw "Input recording check failed. Fixture directory is $fixture." }
