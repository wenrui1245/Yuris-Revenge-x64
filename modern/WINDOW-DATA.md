# Window data and subclass procedures

The modern x64 build uses pointer-sized Win32 APIs to read parent and owner
handles, store owner-draw control data, and install and restore window
procedures. The owner-draw cleanup restores its previous procedure while
it owns the top of the subclass chain. An explicit cleanup retains the old
handler state if a later subclass is still installed.

The x64 options dialog sets slider values before it resizes the controls.
Track bars derive the grip from the current client width and value on each
paint or pointer event. Numeric sliders reserve 50 pixels for the readout.
The `yr_trackbar_layout_check` test in `modern/display/window_check` covers
both layouts, including a resize after setting the value.

During a focused DX11 match the game clips the pointer to the visible viewport
in screen coordinates. The title bar and letterbox areas stay outside it.
Menus, focus loss, minimization, interactive resizing and exit release the clip.
The presentation timer checks for gameplay transitions without updating the
system clip on every frame. The `yr_game_cursor_clip_check` test uses a fake
desktop so it can exercise these transitions without trapping the user's mouse.

## Verify with hidden test windows

Run from the repository root in an x64 Visual Studio Developer PowerShell.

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

## x64 main window lifecycle

The main window and tactical message handlers carry native `WPARAM` and
`LPARAM` values. This preserves the moving rectangle pointer and the capture
window handle. Focus changes apply once per transition and are ignored during
shutdown. A failed main-window creation returns through startup cleanup.

Startup signals and joins the mouse polling thread before releasing capture or
closing the main window. The worker waits on a stop event between polls. A
shutdown timeout ends the process before the window and cursor can be released
under an active callback. Synchronous window destruction also removes timers
owned by the destroyed windows. [DestroyWindow](https://learn.microsoft.com/windows/win32/api/winuser/nf-winuser-destroywindow)

The x64 CTest targets cover window data, [dialog context and results](DIALOG-DATA.md),
and repeated creation of hidden parent and child windows. The lifecycle test
sends focus messages, carries a pointer above 4 GiB through the window procedure,
and confirms the timer and polling counts stay unchanged after closure. It also
checks that an in-flight mouse callback can finish before a timed-out join is
retried, and that polling can restart.

```powershell
cmake --preset v145-x64
cmake --build --preset v145-x64
ctest --preset v145-x64 -R 'yr_(window|dialog)'
```

Fullscreen surface restoration and the active movie window require the full game
runtime to validate.
