# Modern Windows port

The Visual Studio 2026 presets use the v145 toolset. The default x64
target builds the LCW block codec, the existing Pipe and Straw
stream classes, the CRC implementation, and XSurface software drawing with
Alpha and depth buffers. The Win32 preset is for standalone comparison
tests. Game-port changes target x64.

Use Visual Studio 2026 with the Desktop development with C++ workload,
MSVC v145, a Windows SDK, and CMake 4.2 or newer. The default header
input is the TibSun checkout under `reference/tibsun/code`. The upstream
toolchain setup pins that checkout to
`dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4`. Supply
`-DTIBSUN_CODE_DIR=<checkout>/code` when using an existing checkout.

From a Developer PowerShell for Visual Studio:

```powershell
cmake --preset v145-x64
cmake --build --preset v145-x64
ctest --preset v145-x64
```

The core check executable is `yr_modern_check.exe`. It exercises LCW opcode
fixtures, malformed blocks, multi-block Pipe/Straw round trips, CRC32, and
vector pointer indexing with valid, out-of-range, and unaligned addresses.
`yr_raster_check.exe` exercises transparent blits, palette remapping,
and high-color fills with aligned, unaligned, and reverse-stride rows.
It also verifies Alpha and depth buffer address round trips, wrapping
after panning, and a blit that reads Alpha and tests and writes depth.
The isometric tile extra-image check covers clipped source rows,
transparency, lighting, equal-depth pixels and independent buffer wraps.
The TMP file check covers 32-bit offset tables, missing subtiles,
unaligned records, and truncated image or depth data.
`yr_vqa_audio_check.exe` exercises the WinMM timer start and stop and the
VQA audio submission and completion callbacks. It also checks mono and stereo
SND2 PCM output, predictor state, and overlapping compressed and PCM buffers.
The SND1 tests cover 8-bit PCM decoding, packet padding, incomplete reads,
and loading a packet into the temporary or ring buffer.
`yr_vqa_video_check.exe` exercises full-frame decoding for 4×2 and 4×4
indexed blocks, half-resolution 4×4 indexed blocks, and 4×4 RGB555 blocks.
It also checks nonzero draw origins, row padding, and invalid buffer bounds.
The 16-bit lookup-table cases check solid colors, preconverted codebook
pixels, untouched rows in alternate-row mode, and backward row offsets
in delta frames.
The VQA buffer checks exercise allocation and the frame drawer's lock and
unlock events, including a surface address above 4 GiB on x64.
The video checks also cover both VQA LCW reference modes, in-place decoding,
truncated packets, and the decoded sizes of codebooks, palettes, and indices.
`yr_vqa_stream_check.exe` exercises the VQA loop cache, including cache
replay, suspended reads, capacity checks, and resuming the backing stream.
It also checks disk and memory callback seeks, byte probes, and end-of-stream
handling. The MIX playback callback uses offsets relative to its movie entry.
The CMake targets require no game EXE, assets, or Syringe. The original
VC6 source-matching and link commands still select the original LCW code.

The x64 preset also builds `yr_bink_worker.exe` with the Win32 v145
toolset. Place it and the original `BINKW32.DLL` alongside the x64
executable. The worker uses the legacy DLL to decode loose Bink movies
and Bink movies inside MIX archives. It sends frame metadata and shares
decoded pixels with the game, and opens DirectSound in the worker when
the game enables movie audio. The original Win32 build still uses its
direct DLL imports.

The x64 port does not currently build a playable executable. The game
still has x86 drawing and audio assembly, 32-bit assumptions in
pointer handling and serialisation. Port code that uses these dependencies
before adding those modules to the x64 link. Preserve on-disk field widths
regardless of process pointer size.

See the [x64 migration checklist](MIGRATION.md) for current work items.
