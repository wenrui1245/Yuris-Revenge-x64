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

## Pausing a scaled DX11 match

Esc releases the pointer without changing the game window's position or
client size. Only the front end restores a native-size client. On resume,
capture uses the current screen origin and fitted viewport, including a
move made while the menu was open.

The dialog and its owner-drawn controls stay in logical game coordinates.
Both message pumps translate client mouse messages before dispatch. A
physical click can arrive at the main HWND even when it is over a drawn
button. The hit test uses the same pixel-center mapping as gameplay.
Captured controls receive releases outside the viewport so a drag into a
black bar cancels the click. Sliders and scroll bars also translate the
cursor positions they poll during drags.

For an uncaptured mouse event in a scaled modal dialog, one
`ChildWindowFromPointEx` lookup resolves the visible control in the top
dialog's child z-order. This avoids projecting and tracking a second set
of control rectangles on every layout, visibility or focus change. No
per-frame control walk or new persistent window state is needed.

Run `yr_game_dialog_viewport_check` in `modern/display/window_check` for
window placement, upscaling, downscaling, black bars, captured releases,
keyboard input and the transition back to native-size menus. For a game
check, move a windowed 800×600 skirmish off center and resize its client
to 1001×620. Press Esc twice in separate pause/resume cycles. Click the
visible Resume button near its center and right edge. Check that the old
unscaled location no longer activates it and that game frames advance
after each resume. Repeat at 640×520 with a move during pause. Check the
clip against the new viewport, excluding the 20-pixel top and bottom bars.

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
