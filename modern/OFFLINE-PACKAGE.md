# Native x64 offline test package

From the repository root in PowerShell 7 on Windows, provide the already-built
`gamemd_x64.exe`, a version label such as the source commit, and a local
output directory.

```powershell
./modern/package_x64.ps1 `
  -ExecutablePath ./build/v145-x64/modern/game/Release/gamemd_x64.exe `
  -Version local-test `
  -OutputDirectory ./build/offline-package
```

The script checks the input's AMD64 PE32+ executable headers and writes
`ra2-x64-local-test.zip` with four files at the archive root:
`gamemd_x64.exe`, `LICENSE`, `COPYING.md`, and `README.txt`. It reopens the
archive to check each entry and compare its SHA-256 with the input before
publishing the ZIP. The result prints the archive path and executable hash.
Use a new label or output directory for a second package.

The label is supplied by the person packaging the build. The header check
does not establish that the executable came from a particular commit.

Extract the archive locally. Read `README.txt` for the double-click test with
a separate copy of your legally installed game. The default x64 build starts
without an FFmpeg SDK or DLLs. For an executable built with `FFmpeg_ROOT`,
place the matching AMD64 FFmpeg runtime DLLs from the SDK's `bin` directory
beside `gamemd_x64.exe`. See the [native Bink setup](README.md) for the
verified SDK version and DLL list.

To check an extracted copy independently, run
`Get-FileHash -Algorithm SHA256 -LiteralPath <extracted-gamemd_x64.exe>`
and compare its hash with `ExecutableSHA256` printed during packaging.
