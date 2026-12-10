# Modern Windows build baseline

The game port targets x64. The original x86 engine is the behavioral
reference. The Win32 CMake preset runs the existing standalone comparisons.

Install Visual Studio 2026 with the Desktop development with C++ workload,
the v145 toolset for x86 and x64, and a Windows SDK. Use CMake 4.2 or newer.
The x64 preset builds the Bink helper with the x86 toolset, so it needs both
architectures installed. In Developer PowerShell, use `cmake --version` and
`cmake --list-presets` to check the CMake installation.

From the repository root, prepare the reference headers at the revision used
by the original build. This is the only reference checkout needed for the
modern test targets.

```powershell
$tibsunRevision = 'dbfbfbfaac40364ce7e1cd8fad7bcade5c6fb0d4'
New-Item -ItemType Directory -Force reference | Out-Null
git clone --filter=blob:none --no-checkout https://github.com/OpenTS-Developers/TibSun.git reference/tibsun
git -C reference/tibsun checkout --detach $tibsunRevision
git -C reference/tibsun rev-parse HEAD
```

For an existing checkout at that revision, pass its `code` directory as
`-DTIBSUN_CODE_DIR=<checkout>/code` during configuration.

```powershell
cmake --preset v145-win32
cmake --build --preset v145-win32
ctest --preset v145-win32

cmake --preset v145-x64
cmake --build --preset v145-x64
ctest --preset v145-x64
```

For a build outside the checkout, add `-B <directory>` to the configure command.
Use `cmake --build <directory> --config Release` and
`ctest --test-dir <directory> -C Release --output-on-failure` for that directory.
Use a separate directory for each architecture.

## Verified baseline

At `dff6501b`, both presets configured and built from empty directories with
Visual Studio 2026, MSVC 19.51.36263.0, Windows SDK 10.0.26100.0, and
CMake 4.3.1-msvc1. Each Release configuration passed all five CTest tests.
The x64 build also produced the Win32 Bink helper.

These tests require no retail executable, game resources, Bink DLL, or Syringe.
They verify the current CMake targets. The game executable still needs a
complete modern link and startup test.
