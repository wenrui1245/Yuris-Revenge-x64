// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <windows.h>

class MouseWorker {
public:
    using Poll = void (*)(void*);

    MouseWorker() = default;
    ~MouseWorker();
    MouseWorker(const MouseWorker&) = delete;
    MouseWorker& operator=(const MouseWorker&) = delete;

    bool Start(Poll callback, void* context);
    bool Stop(DWORD timeout);

private:
    static DWORD WINAPI Run(void* parameter);

    HANDLE thread = nullptr;
    HANDLE stopEvent = nullptr;
    Poll poll = nullptr;
    void* context = nullptr;
};
