# AbstractClass reference slot

`ObjectClass::Load` registers `AbstractClass::unknown_18` with the swizzle
manager. Registering a nonzero ID immediately clears the supplied
`void **` slot. In an x64 build the former four-byte field was too small
for that write and the next four bytes held `RefCount`.

The modern declaration uses `void *` storage and the load path passes its
address directly. The field keeps its existing name and registration
behavior. Its width and following member offsets in the x64 layout now
follow the pointer-sized field.

| v145 build | Slot offset | Slot width | RefCount offset |
| --- | ---: | ---: | ---: |
| Win32 | 24 | 4 | 28 |
| x64 | 40 | 8 | 48 |

The standalone check uses the actual class declaration and swizzle
manager. It checks that clearing the slot and resolving a low-address
reference token preserve an adjacent four-byte reference count.
Configure the [modern build](BUILD.md) first to generate the headers,
then run this from the repository root in the matching Visual Studio
Developer PowerShell.

```powershell
# Use build/v145-win32 in the x86 Developer PowerShell.
$swizzleCheckDir = 'build/v145-x64'
$swizzleHeaders = "$swizzleCheckDir/legacy-headers"
cl /nologo /W1 /EHsc /std:c++20 /DNDEBUG /DWIN32 /DYR_MODERN_BUILD "/I$swizzleHeaders" "/Fo$swizzleCheckDir/" "/Fe$swizzleCheckDir/swizzle_slot_check.exe" modern/swizzle_slot_check.cpp src/swizzle.cpp /link uuid.lib
& "$swizzleCheckDir/swizzle_slot_check.exe"
```

The existing manager still matches 32-bit IDs and truncates the resolved
address on writeback. That interface, the failure-path cleanup, and
versioned serialization need separate changes. `AbstractClass::Save`
writes native object bytes, so the x64 field layout affects that image.
Neither old-save import nor x64 save/load is validated by this check.
