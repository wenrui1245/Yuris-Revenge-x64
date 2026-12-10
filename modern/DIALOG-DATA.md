# Dialog context and results

The migrated dialogs install a pointer-sized context in `DWLP_USER`
before running their `WM_INITDIALOG` callback. They use native `DLGPROC`
return types, including when the shared handler returns a brush handle.
The common modeless dialog runner returns an `INT_PTR`, so it can return a
movie-list item pointer as well as a numeric menu selection.

This covers the main, single-player and special menus, the movie list,
campaign selection, version and confirmation dialogs, and the campaign,
multiplayer and skirmish score dialogs. A window-close request goes through
each migrated dialog's own cancel, back or continue command. The command
updates the caller's result, then the usual owner code destroys the dialog.

## Run the standalone check

Run from the repository root in the x86 and x64 Visual Studio Developer
PowerShells.

```powershell
$dialogCheckDir = "build/dialog-data-$env:VSCMD_ARG_TGT_ARCH"
New-Item -ItemType Directory -Force $dialogCheckDir | Out-Null
cl /nologo /W4 /EHsc /std:c++20 "/Fo$dialogCheckDir/" "/Fe$dialogCheckDir/dialog_data_check.exe" modern/dialog_data_check.cpp /link user32.lib
& "$dialogCheckDir/dialog_data_check.exe"
```

The check creates and destroys hidden Win32 dialogs repeatedly. It verifies
initialization before the first callback, the confirm result, Escape's
`IDCANCEL` message, and `WM_CLOSE`. On x64 it uses an address above 4 GiB
for the context and confirms that its full value survives result transfer.

The existing generic `BeginDialog` parameter still uses the legacy
32-bit packet. Callers that pass an object through that parameter require
their own migration. The hidden-window check does not exercise the complete
game menus or score screens.
