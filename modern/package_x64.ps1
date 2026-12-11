#Requires -Version 5.1
# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [string]$ExecutablePath,
    [ValidatePattern('\A[A-Za-z0-9][A-Za-z0-9._-]{0,63}\z')][string]$Version,
    [string]$OutputDirectory,
    [string]$FFmpegRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if ($PSVersionTable.PSEdition -eq 'Desktop') {
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
}

function Get-LocalPath([string]$Path) {
    $provider = $null
    $drive = $null
    $resolved = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath(
        $Path, [ref]$provider, [ref]$drive)
    if ($provider.Name -ne 'FileSystem' -or $resolved.StartsWith('\\') -or
        [IO.DriveInfo]::new([IO.Path]::GetPathRoot($resolved)).DriveType -eq [IO.DriveType]::Network) {
        throw 'Use a local filesystem path.'
    }
    return $resolved
}

function Assert-X64Image([IO.FileStream]$Stream, [switch]$Dll) {
    $reader = [IO.BinaryReader]::new($Stream, [Text.Encoding]::ASCII, $true)
    try {
        if ($Stream.Length -lt 64 -or $reader.ReadUInt16() -ne 0x5a4d) {
            throw 'Input has no valid DOS header.'
        }
        $Stream.Position = 0x3c
        $peOffset = [long]$reader.ReadUInt32()
        if ($peOffset -lt 64 -or $peOffset -gt $Stream.Length - 24) {
            throw 'Input has an invalid PE header offset.'
        }
        $Stream.Position = $peOffset
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) {
            throw "Input must be an AMD64 PE image: $($Stream.Name)"
        }
        $sections = $reader.ReadUInt16()
        $Stream.Position = $peOffset + 20
        $optionalSize = $reader.ReadUInt16()
        $flags = $reader.ReadUInt16()
        # PE32+ has 112 fixed optional-header bytes, before data directories.
        $isDll = ($flags -band 0x2000) -ne 0
        if ($optionalSize -lt 112 -or $sections -eq 0 -or
            $peOffset + 24 + $optionalSize + 40 * $sections -gt $Stream.Length -or
            $reader.ReadUInt16() -ne 0x20b -or ($flags -band 0x0002) -eq 0 -or $isDll -ne $Dll.IsPresent) {
            throw "Wrong PE32+ image type or invalid headers: $($Stream.Name)"
        }
    } finally {
        $reader.Dispose()
    }
}

function Add-CheckedEntry([IO.Compression.ZipArchive]$Archive, [string]$Name, [IO.Stream]$Source) {
    $Source.Position = 0
    $hash = (Get-FileHash -InputStream $Source -Algorithm SHA256).Hash
    $Source.Position = 0
    $entry = $Archive.CreateEntry($Name, [IO.Compression.CompressionLevel]::Optimal)
    $entry.LastWriteTime = [DateTimeOffset]::new(2000, 1, 1, 0, 0, 0, [TimeSpan]::Zero)
    $destination = $entry.Open()
    try {
        $Source.CopyTo($destination)
    } finally {
        $destination.Dispose()
    }
    return @{ Hash = $hash; Length = $Source.Length }
}

function Assert-Archive([string]$Path, [hashtable]$Expected) {
    $archive = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        if ($archive.Entries.Count -ne $Expected.Count) {
            throw 'The archive does not contain exactly the expected files.'
        }
        $names = [Collections.Generic.HashSet[string]]::new([StringComparer]::Ordinal)
        foreach ($entry in $archive.Entries) {
            $name = $entry.FullName
            if ($name -cnotin $Expected.Keys -or !$names.Add($name)) {
                throw "Unexpected or duplicate archive entry: $name"
            }
            $content = $entry.Open()
            try {
                $hash = (Get-FileHash -InputStream $content -Algorithm SHA256).Hash
                if ($entry.Length -ne $Expected[$name].Length -or $hash -cne $Expected[$name].Hash) {
                    throw "Archive contents do not match the input: $name"
                }
            } finally {
                $content.Dispose()
            }
        }
    } finally {
        $archive.Dispose()
    }
}

$repo = Split-Path -Parent $PSScriptRoot
if (!$ExecutablePath) {
    $gameBuild = Join-Path $repo 'build/v145-x64/modern/game'
    $candidates = foreach ($configuration in 'Release', 'RelWithDebInfo') {
        $candidate = Join-Path $gameBuild "$configuration/gamemd_x64.exe"
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            Get-Item -LiteralPath $candidate
        }
    }
    $latest = $candidates | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
    if (!$latest) {
        throw 'Build the v145-x64 game target in Release or RelWithDebInfo first, or provide -ExecutablePath.'
    }
    $ExecutablePath = $latest.FullName
}
if (!$OutputDirectory) {
    $OutputDirectory = Join-Path $repo 'build/offline-package'
}

$exe = Get-LocalPath $ExecutablePath
if ([IO.Path]::GetFileName($exe) -ne 'gamemd_x64.exe') {
    throw 'Select the already-built gamemd_x64.exe.'
}
$output = Get-LocalPath $OutputDirectory
$buildDate = [IO.File]::GetLastWriteTime($exe).ToString('yyyy-MM-dd', [Globalization.CultureInfo]::InvariantCulture)
if (!$Version) {
    $Version = $buildDate
}

if (!$FFmpegRoot) {
    # The CMake layout is <build>/modern/game/<configuration>/gamemd_x64.exe.
    $cache = Join-Path ([IO.Path]::GetDirectoryName($exe)) '../../../CMakeCache.txt'
    if (Test-Path -LiteralPath $cache -PathType Leaf) {
        $sdkSetting = Select-String -LiteralPath $cache -Pattern '^FFmpeg_ROOT:[^=]+=(.*)$' | Select-Object -First 1
        if ($sdkSetting) {
            $FFmpegRoot = $sdkSetting.Matches[0].Groups[1].Value
        }
    }
}
if (!$FFmpegRoot) {
    throw 'Configure FFmpeg_ROOT and rebuild to package native Bink, or specify the matching SDK with -FFmpegRoot.'
}

$sdk = Get-LocalPath $FFmpegRoot
$bin = Join-Path $sdk 'bin'
$runtime = foreach ($component in 'avcodec', 'avformat', 'avutil', 'swresample', 'swscale') {
    $dlls = @(Get-ChildItem -LiteralPath $bin -Filter "$component-*.dll" -File)
    if ($dlls.Count -ne 1) {
        throw "Expected exactly one $component runtime DLL in $bin."
    }
    $dlls[0]
}
$ffmpegLicense = Join-Path $sdk 'LICENSE.txt'
$sdkName = Split-Path -Leaf $sdk

$readme = @"
Yuris Revenge x64 offline test package
Build date: $buildDate
Build label: $Version
FFmpeg SDK: $sdkName

1. Unzip the package with Extract All.
2. Copy gamemd_x64.exe and the FFmpeg DLLs into a separate local test copy of
   your legally installed Yuri's Revenge game directory.
3. Open that test directory in File Explorer and double-click gamemd_x64.exe.

Keep the bundled AMD64 FFmpeg DLLs alongside gamemd_x64.exe for Bink playback.
See FFmpeg-LICENSE.txt for the license included with the FFmpeg SDK.
"@
$readmeBytes = [Text.Encoding]::UTF8.GetBytes(($readme -replace '\r?\n', "`r`n") + "`r`n")

$source = [IO.File]::OpenRead($exe)
$temporary = $null
try {
    Assert-X64Image $source
    [IO.Directory]::CreateDirectory($output) | Out-Null
    $candidate = Join-Path $output ('.ra2-x64-' + [guid]::NewGuid().ToString('N') + '.tmp')
    $stream = [IO.File]::Open($candidate, [IO.FileMode]::CreateNew)
    $temporary = $candidate
    $expected = @{}
    try {
        $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create, $true)
        try {
            $expected['gamemd_x64.exe'] = Add-CheckedEntry $archive 'gamemd_x64.exe' $source
            foreach ($dll in $runtime) {
                $binary = [IO.File]::OpenRead($dll.FullName)
                try {
                    Assert-X64Image $binary -Dll
                    $expected[$dll.Name] = Add-CheckedEntry $archive $dll.Name $binary
                } finally {
                    $binary.Dispose()
                }
            }
            $license = [IO.File]::OpenRead($ffmpegLicense)
            try {
                $expected['FFmpeg-LICENSE.txt'] = Add-CheckedEntry $archive 'FFmpeg-LICENSE.txt' $license
            } finally {
                $license.Dispose()
            }
            foreach ($notice in @('LICENSE', 'COPYING.md')) {
                $license = [IO.File]::OpenRead((Join-Path $repo $notice))
                try {
                    $expected[$notice] = Add-CheckedEntry $archive $notice $license
                } finally {
                    $license.Dispose()
                }
            }
            $instructions = [IO.MemoryStream]::new($readmeBytes)
            try {
                $expected['README.txt'] = Add-CheckedEntry $archive 'README.txt' $instructions
            } finally {
                $instructions.Dispose()
            }
        } finally {
            $archive.Dispose()
        }
    } finally {
        $stream.Dispose()
    }

    Assert-Archive $temporary $expected
    # Publish the verified ZIP without replacing an earlier package of the same date.
    for ($index = 1; ; $index++) {
        $suffix = if ($index -eq 1) { '' } else { " ($index)" }
        $archivePath = Join-Path $output "Yuris Revenge x64 $buildDate$suffix.zip"
        try {
            [IO.File]::Move($temporary, $archivePath)
            $temporary = $null
            break
        } catch [IO.IOException] {
            if (![IO.File]::Exists($archivePath)) { throw }
        }
    }
    [pscustomobject]@{
        Archive = $archivePath
        Executable = $exe
        BuildDate = $buildDate
        Version = $Version
        ExecutableSHA256 = $expected['gamemd_x64.exe'].Hash
    }
} finally {
    $source.Dispose()
    if ($temporary) {
        [IO.File]::Delete($temporary)
    }
}
