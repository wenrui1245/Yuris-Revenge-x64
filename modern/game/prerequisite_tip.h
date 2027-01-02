// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>

class HouseClass;
class TechnoTypeClass;

namespace AresRequirements {
// For a locked production cameo only. Empty when no prerequisite explains the lock.
void DescribeLock(std::wstring& out, HouseClass const& owner, TechnoTypeClass const& type,
    std::wstring const& unbuildable, bool chinese = false);
}
