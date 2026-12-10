# Window data and subclass procedures

The modern build uses pointer-sized Win32 APIs to read parent and owner
handles, store owner-draw control data, and install and restore window
procedures. The owner-draw cleanup restores its previous procedure while
it owns the top of the subclass chain. An explicit cleanup retains the old
handler state if a later subclass is still installed.

## Verify with hidden test windows

Run from the repository root in each of the x86 and x64 Visual Studio
Developer PowerShells.

```powershell
$windowCheckDir = "build/window-data-$env:VSCMD_ARG_TGT_ARCH"
New-Item -ItemType Directory -Force $windowCheckDir | Out-Null
cl /nologo /W4 /EHsc /std:c++20 "/Fo$windowCheckDir/" "/Fe$windowCheckDir/window_data_check.exe" modern/window_data_check.cpp /link user32.lib
& "$windowCheckDir/window_data_check.exe"
```

The test checks child parents and popup owners, stores a user-data pointer,
and forwards a message through the saved window procedure before restoring
it. On x64 the pointer is backed by memory above 4 GiB with its low 32 bits
zero. It also checks cleanup with a later subclass still attached.

`winfix.cpp` and `ownrdraw.cpp` compile as individual files with v145 on
both architectures. The Win32 file check uses `/Gr` for the existing
fastcall declarations. See [Dialog context and results](DIALOG-DATA.md) for
the separate dialog-data work. The full game window lifecycle still needs
runtime validation.
