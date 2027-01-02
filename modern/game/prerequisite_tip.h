// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

class HouseClass;
class TechnoTypeClass;

namespace AresRequirements {
// The same checklist is consumed as source markup in rules checks and as
// compiled text by the HUD. Never parse localized building names as markup.
struct ChecklistColors {
    std::wstring met = L"[color=#69E694]", missing = L"[color=#FF7272]", end = L"[/color]";

    void Compile(void (*compile)(std::wstring&)) {
        auto codes = met + L"|" + end + L"|" + missing + L"|" + end;
        compile(codes);
        if (codes.find(L'[') != codes.npos) {
            met.clear();
            missing.clear();
            end.clear();
            return;
        }
        const auto first = codes.find(L'|'), second = codes.find(L'|',first+1);
        met = codes.substr(0,first);
        end = codes.substr(first+1,second-first-1);
        missing = codes.substr(second+1,codes.rfind(L'|')-second-1);
    }
};
// For a locked production cameo only. Empty when no prerequisite explains the lock.
void DescribeLock(std::wstring& out, HouseClass const& owner, TechnoTypeClass const& type,
    std::wstring const& unbuildable, bool chinese = false, const ChecklistColors& colors = {});
}
