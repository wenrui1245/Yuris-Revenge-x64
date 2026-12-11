# Native x64 offline test package

Build the v145-x64 game with `FFmpeg_ROOT` set to the AMD64 shared SDK. Then
double-click `package_x64.cmd` in the repository root. It uses Windows
PowerShell 5.1, selects the newest `gamemd_x64.exe` from the v145-x64 Release and
RelWithDebInfo directories, and reads `FFmpeg_ROOT` from the build's CMake cache.
Run `package_x64.cmd --no-pause` to skip the final prompt when scripting.

The output is `build/offline-package/Yuris Revenge x64 YYYY-MM-DD.zip`. The date
comes from the EXE's last-write time. If a package already has that name, the
script adds `(2)`, `(3)`, and so on.

For an executable outside the CMake build tree, pass the same SDK used to link it:

```powershell
./modern/package_x64.ps1 `
  -ExecutablePath D:/local-build/gamemd_x64.exe `
  -FFmpegRoot C:/path/to/ffmpeg-sdk `
  -OutputDirectory ./build/offline-package
```

The ZIP contains `gamemd_x64.exe` and the SDK's `avcodec`, `avformat`, `avutil`,
`swresample`, and `swscale` runtime DLLs beside it. It also includes the project
license files, `FFmpeg-LICENSE.txt`, and `README.txt`. The script checks the
AMD64 PE32+ headers and verifies the SHA-256 of every ZIP entry before publishing.

Extract the ZIP and copy its EXE and DLLs into a test copy of your installed
Yuri's Revenge game directory. See the [native Bink setup](../README.md#optional-bink-video-playback)
for the supported SDK and build commands.
