# Modern build source inventory

This inventory compares the reconstructed game inputs under `src/` with
the Release targets that CMake actually configures for v145. The CMake
File API reports the sources selected in each of the Win32 and x64
configurations.

## Generate the inventory

Set up the reference headers and toolchain using the [build baseline](BUILD.md).
Run the query preparation before configuring. Python 3.10 or newer is sufficient.

```powershell
python modern/source_inventory.py --prepare
cmake --preset v145-win32
cmake --preset v145-x64
python modern/source_inventory.py --output build/source-inventory.json
```

When configuring with custom build directories, pass the same
`--win32 <directory>` and `--x64 <directory>` to both Python commands.
The script verifies the checkout, Release configuration, toolset and each
architecture before reporting the sources. The JSON has two sections.

- `game_inputs` lists every C++ unit, assembly unit and Windows resource
  script under `src/`. An empty `targets` object means the file has no
  compile target in these builds. The optional `replacement_paths` field
  describes existing replacements at the function or feature level.
- `configured_targets` lists the compiled inputs and emitted link-library
  fragments for each configured library and executable. Use the target
  names to distinguish core coverage from files compiled only for
  tests. Target membership describes configuration. Build results and
  unresolved symbols require separate diagnostics. The
  [full compile probe](COMPILE-PROBE.md) records build results by input.

## Baseline coverage

| Game inputs in `src/` | In tree | In modern Win32 targets | In modern x64 targets |
| --- | ---: | ---: | ---: |
| C++ | 448 | 16 | 19 |
| Assembly | 18 | 0 | 0 |
| Resource scripts | 1 | 0 | 0 |

These counts describe the initial inventory at `aaf93319`. The x64
configuration now also provides [`yr_game_x64`](game/CMakeLists.txt) as an
explicit target outside the default build. Regenerate the JSON for current counts.

## Resources and libraries for the game link

- `src/resources/gamemd.rc` supplies the reconstructed dialog, menu and
  version templates. Its IDs come from `src/resources/resource_ids.h`.
  The original link also uses locally sourced artwork described by
  `src/resources/artwork_groups.csv`. The CMake test configurations have
  no game resource target. See the
  [original resource build](../tools/exelink/README.md).
- The original link uses the VC6 CRT and C++ support libraries
  `LIBCMT`, `COMSUPP`, `LIBCPMT`, `OLDNAMES` and `UUID`. It also
  uses Windows imports for `KERNEL32`, `USER32`, `GDI32`, `ADVAPI32`,
  `SHELL32`, `OLE32`, `OLEAUT32`, `WINMM`, `WSOCK32`, `DDRAW`,
  `DSOUND`, `VERSION`, `COMCTL32` and `IMM32`. The complete
  modern game link still needs its own v145 runtime and import-library
  verification. See the [original link configuration](../tools/exelink/link.py)
  and [import list](../tools/exelink/link_diag.py).
- The original Bink import library is generated from
  `tools/exelink/binkw32.def`. The x64 configuration reports
  `modern/bink/unavailable.cpp` by default. Configure x64 with
  `FFmpeg_ROOT` to report the native decoder and audio sources and their
  link-library entries. See the [native Bink setup](README.md) for the
  required runtime DLLs.
