// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace DialogPaintBudget {

// These scopes cover synchronous UI waits on the game thread.
class Scope {
public:
    explicit Scope(bool enabled) noexcept : Previous(Active_Scope)
    {
        Active_Scope = Previous || enabled;
    }

    ~Scope() { Active_Scope = Previous; }

    Scope(const Scope &) = delete;
    Scope &operator=(const Scope &) = delete;

    static bool Active() noexcept { return Active_Scope; }

private:
    static inline thread_local bool Active_Scope = false;
    bool Previous;
};

} // namespace DialogPaintBudget
