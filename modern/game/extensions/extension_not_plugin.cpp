// SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>

extern "C" __declspec(dllexport) int NotAnExtension() { return 1; }
BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) SetEnvironmentVariableW(L"YR_AUTOLOAD_PROBE_EXECUTED", L"1");
    return TRUE;
}
