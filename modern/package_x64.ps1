#Requires -Version 7.0
# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$ExecutablePath,
    [Parameter(Mandatory)][ValidatePattern('\A[A-Za-z0-9][A-Za-z0-9._-]{0,63}\z')][string]$Version,
    [Parameter(Mandatory)][string]$OutputDirectory
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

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

function Assert-X64Executable([IO.FileStream]$Stream) {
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
            throw 'Input must be an AMD64 PE image.'
        }
        $sections = $reader.ReadUInt16()
        $Stream.Position = $peOffset + 20
        $optionalSize = $reader.ReadUInt16()
        $flags = $reader.ReadUInt16()
        # PE32+ has 112 fixed optional-header bytes, before data directories.
        if ($optionalSize -lt 112 -or $sections -eq 0 -or
            $peOffset + 24 + $optionalSize + 40 * $sections -gt $Stream.Length -or
            $reader.ReadUInt16() -ne 0x20b -or ($flags -band 0x0002) -eq 0 -or ($flags -band 0x2000) -ne 0) {
            throw 'Input must have valid PE32+ executable headers.'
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

$exe = Get-LocalPath $ExecutablePath
if ([IO.Path]::GetFileName($exe) -ne 'gamemd_x64.exe') {
    throw 'Select the already-built gamemd_x64.exe.'
}
$output = Get-LocalPath $OutputDirectory
$archivePath = Join-Path $output "ra2-x64-$Version.zip"
$repo = Split-Path -Parent $PSScriptRoot
$readme = @"
RA2 x64 offline test package
Build label: $Version

1. Unzip the package with Extract All.
2. Copy gamemd_x64.exe into a separate local test copy of your legally installed
   Yuri's Revenge game directory, alongside its installed game data.
3. Open that test directory in File Explorer and double-click gamemd_x64.exe.

This package supplies the executable, license files, and these instructions.
Use the game files already available in your test copy. The default x64 build
starts without FFmpeg. For a build with native Bink enabled, place the matching
AMD64 FFmpeg runtime DLLs from the SDK's bin directory beside gamemd_x64.exe.
Use the same SDK version that was used to build the executable.
"@
$readmeBytes = [Text.Encoding]::UTF8.GetBytes(($readme -replace '\r?\n', "`r`n") + "`r`n")

$source = [IO.File]::OpenRead($exe)
$temporary = $null
try {
    Assert-X64Executable $source
    if (Test-Path -LiteralPath $archivePath) {
        throw "Archive already exists: $archivePath"
    }
    [IO.Directory]::CreateDirectory($output) | Out-Null
    $candidate = Join-Path $output ('.ra2-x64-' + [guid]::NewGuid().ToString('N') + '.tmp')
    $stream = [IO.File]::Open($candidate, [IO.FileMode]::CreateNew)
    $temporary = $candidate
    $expected = @{}
    try {
        $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create, $true)
        try {
            $expected['gamemd_x64.exe'] = Add-CheckedEntry $archive 'gamemd_x64.exe' $source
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
    # Publish the verified ZIP without replacing another file.
    [IO.File]::Move($temporary, $archivePath)
    $temporary = $null
    [pscustomobject]@{
        Archive = $archivePath
        Version = $Version
        ExecutableSHA256 = $expected['gamemd_x64.exe'].Hash
    }
} finally {
    $source.Dispose()
    if ($temporary) {
        [IO.File]::Delete($temporary)
    }
}
