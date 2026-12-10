// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "abstract.h"
#include "swizzle.h"

#include <cstddef>
#include <cstdio>
#include <type_traits>

// The standalone test links the real swizzle manager without app.cpp.
EXTERN_C const IID IID_ISwizzle = {0x59D55098, 0xFDD8, 0x4806, {0xA7, 0x0C, 0x6A, 0x82, 0x15, 0x02, 0x5B, 0xDF}};

using Reference_Slot = decltype(AbstractClass::unknown_18);
using Ref_Count = decltype(AbstractClass::RefCount);
static_assert(std::is_same_v<Reference_Slot, void*>);
static_assert(sizeof(void*) == 8, "This check targets the x64 engine");
static_assert(sizeof(Ref_Count) == 4);
static_assert(offsetof(AbstractClass, RefCount) >= offsetof(AbstractClass, unknown_18) + sizeof(Reference_Slot));

int main()
{
    constexpr SwizzleID id = 0x123400000013ULL;
    constexpr Ref_Count sentinel = 0x12345678;
    struct {
        Reference_Slot reference;
        Ref_Count refCount;
    } fields{reinterpret_cast<void*>(static_cast<ULONG_PTR>(id)), sentinel};

    auto* target = reinterpret_cast<void*>(static_cast<ULONG_PTR>(0x123410203040ULL));
    Swizzler.Here_I_Am(id, target);
    Swizzle_Pointer(&fields.reference);
    const bool clearedOnlyReference = fields.reference == nullptr && fields.refCount == sentinel;
    Swizzler.Reset();
    if (!clearedOnlyReference || fields.reference != target || fields.refCount != sentinel) {
        std::fprintf(stderr, "Swizzle modified storage outside the reference slot\n");
        return 1;
    }
    std::printf("AbstractClass slot offset %zu, slot width %zu, RefCount offset %zu\n",
        offsetof(AbstractClass, unknown_18), sizeof(Reference_Slot), offsetof(AbstractClass, RefCount));
    std::puts("Swizzle cleared and resolved the reference slot without changing RefCount");
}
