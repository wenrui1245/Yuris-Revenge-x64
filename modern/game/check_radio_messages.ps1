# SPDX-License-Identifier: GPL-3.0-or-later
# Run from a VS x64 developer shell. BuildDirectory must be outside source control.
param([Parameter(Mandatory)][string]$BuildDirectory)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$out = [IO.Path]::GetFullPath($BuildDirectory)
$null = New-Item -ItemType Directory -Path $out -Force
$encoding = [Text.UTF8Encoding]::new($false)

# Keep the executable test tied to production function bodies, rather than a
# second implementation. Everything between function markers is copied verbatim.
$bodies = foreach ($entry in @(
    @('src/radio.cpp', 'RadioMessageType RadioClass::Transmit_Message('),
    @('src/radio.cpp', 'void RadioClass::SendToEachLink('),
    @('src/foot.cpp', 'RadioMessageType FootClass::Receive_Message('),
    @('src/aircraft.cpp', 'RadioMessageType AircraftClass::Receive_Message(')
)) {
    $source = [IO.File]::ReadAllText((Join-Path $repo $entry[0]))
    $pattern = '(?ms)^' + [regex]::Escape($entry[1]) + '.*?(?=^// (?:FUNCTION|SYNTHETIC|TEMPLATE):|\z)'
    $matches = [regex]::Matches($source, $pattern)
    $expected = if ($entry[1] -like '*Transmit_Message*') { 3 } else { 1 }
    if ($matches.Count -ne $expected) { throw "Unexpected function count for $($entry[1])" }
    foreach ($match in $matches) { $match.Value }
}
[IO.File]::WriteAllText((Join-Path $out 'radio_message_bodies.inc'), ($bodies -join "`n"), $encoding)

# Use real game declarations to check every virtual signature independently of
# the lightweight runtime fixture. Also guard the legacy global's storage width.
$signatureCheck = @'
#include "always.h"
#include "geometry.h"
#include "aircraft.h"
#include "unit.h"
#include "building.h"
#include <type_traits>
template<class T> using Receive = RadioMessageType (T::*)(RadioClass *, RadioMessageType, RadioMessageParam &);
#define CHECK_RECEIVE(T) static_assert(std::is_same_v<decltype(&T::Receive_Message), Receive<T>>)
CHECK_RECEIVE(ObjectClass);
CHECK_RECEIVE(RadioClass);
CHECK_RECEIVE(TechnoClass);
CHECK_RECEIVE(FootClass);
CHECK_RECEIVE(AircraftClass);
CHECK_RECEIVE(UnitClass);
CHECK_RECEIVE(BuildingClass);
static_assert(std::is_same_v<decltype(LParam), int> && sizeof(LParam) == 4);
static_assert(sizeof(RadioMessageParam) == sizeof(void *));
'@
[IO.File]::WriteAllText((Join-Path $out 'radio_message_signatures.cpp'), $signatureCheck, $encoding)
$headers = Join-Path $out 'legacy-headers'
if (!(Test-Path (Join-Path $headers 'always.h'))) {
    throw 'Configure CMake in BuildDirectory first to generate current legacy-headers.'
}
& cl.exe /nologo /c /std:c++20 /DWIN32 /DYR_MODERN_BUILD /DNDEBUG "/I$headers" "/I$repo/modern" "/Fo$out/radio_message_signatures.obj" (Join-Path $out 'radio_message_signatures.cpp')
if ($LASTEXITCODE) { throw 'Radio virtual signatures failed to compile' }
$legacyTypeCheck = @'
#include "radio.hh"
#include <type_traits>
static_assert(std::is_same_v<RadioMessageParam, int> && sizeof(RadioMessageParam) == 4);
'@
[IO.File]::WriteAllText((Join-Path $out 'radio_message_legacy_type.cpp'), $legacyTypeCheck, $encoding)
& cl.exe /nologo /c /std:c++20 "/I$repo/include" "/Fo$out/radio_message_legacy_type.obj" (Join-Path $out 'radio_message_legacy_type.cpp')
if ($LASTEXITCODE) { throw 'Legacy radio parameter type changed' }
& cl.exe /nologo /std:c++20 /EHsc /W4 /DYR_MODERN_BUILD "/I$repo/include" "/I$out" "/Fo$out/radio_message_check.obj" "/Fe$out/radio_message_check.exe" (Join-Path $PSScriptRoot 'radio_message_check.cpp') /link /DYNAMICBASE /HIGHENTROPYVA
if ($LASTEXITCODE) { throw 'Radio runtime check failed to compile' }
& (Join-Path $out 'radio_message_check.exe')
if ($LASTEXITCODE) { throw 'Radio runtime check failed' }
