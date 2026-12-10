# Full compile probe

The probe runs the v145 tools on each game input in the [source inventory](INVENTORY.md).
It uses the current CMake header overlay and writes one log and one result per
input. It compiles translation units separately and does no game linking.

## Reproduce the probe

Prepare the toolchain and TibSun revision from the [build baseline](BUILD.md).
Run these commands in their respective Visual Studio Developer PowerShell
environments. The output directory for each run must be new.

```powershell
# x86 Developer PowerShell
python modern/compile_probe.py --arch Win32 --output build/compile-probe/Win32

# x64 Developer PowerShell
python modern/compile_probe.py --arch x64 --output build/compile-probe/x64
```

Use `--tibsun <checkout>/code` for an existing reference checkout outside
`reference/tibsun`. Use `--jobs` to set the process limit and repeat
`--source src/file.cpp` to check selected inputs. The probe returns 0 when all
selected inputs compile, 1 when any fail, and 2 for invalid arguments or a
toolchain or configuration failure.

The C++ probe uses C++20, the modern definitions, `/MD`, `/EHsc`,
`/W3`, and `/Zc:strictStrings-` for legacy mutable string declarations.
The Win32 probe uses the modern default calling convention. It can expose
declarations that used VC6's project-wide `/Gr` setting to agree with an
explicit `__fastcall` declaration. Win32 assembly uses MASM's x86 driver.
The x64 run feeds the original assembly to ML64 to record incompatibilities.
Resource compilation covers the checked-in RC template.

`report.json` records the compiler version, flags, result and log for each
file. A failed input records its first error and a category for missing
includes, tool or dependency errors, assembly, pointer width or callback ABI,
or C++ and API compatibility. The categories describe the first diagnostic.
Pointer-width warnings also appear as a separate field, including when a
translation unit compiles successfully.

## Baseline results

Both probes used MSVC 19.51.36263.0 and Windows SDK 10.0.26100.0, starting
with empty output directories at source baseline `aaf93319`.

| Input | Attempted per architecture | Win32 compiled | x64 compiled |
| --- | ---: | ---: | ---: |
| C++ | 448 | 365 | 367 |
| Assembly | 18 | 18 | 0 |
| Windows resource script | 1 | 1 | 1 |
| Total | 467 | 384 | 368 |

On x64, the first errors split into 54 C++ or API compatibility failures,
25 pointer-width or callback ABI failures, and 20 assembly failures.
Another 31 x64 inputs compiled while emitting pointer-width warnings.

- `src/winfix.cpp` and `src/ownrdraw.cpp` use the old window-data indices
  and report truncation warnings in the x64 compile.
- `src/facing.cpp` reports a dialog callback mismatch on x64.
  `src/mpu.cpp` reaches inline assembly that the x64 compiler rejects.
- `src/startup.cpp` fails on both architectures when `WinMain` combines
  structured exception handling with C++ object unwinding.
- `src/conquer.cpp` first fails in the legacy lobby header's `time_t`
  declaration on both architectures. Additional errors can surface after a
  shared declaration is corrected.

An object file confirms compilation under this profile. Game-link
dependencies, runtime pointer behavior and startup require separate checks.
