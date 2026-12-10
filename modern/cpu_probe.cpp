// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_probe.h"
#include "getcpu.h"

#include <algorithm>
#include <cstring>
#include <intrin.h>

CpuProbe::Identity CpuProbe::Decode(const Registers& vendorLeaf, const Registers& featureLeaf)
{
    Identity identity;
    std::memcpy(identity.vendor.data(), &vendorLeaf[1], 4);
    std::memcpy(identity.vendor.data() + 4, &vendorLeaf[3], 4);
    std::memcpy(identity.vendor.data() + 8, &vendorLeaf[2], 4);

    if (vendorLeaf[0] >= 1) {
        identity.baseFamily = (featureLeaf[0] >> 8) & 0xF;
        identity.baseModel = (featureLeaf[0] >> 4) & 0xF;
        identity.mmx = identity.baseFamily >= 5 && (featureLeaf[3] & (1 << 23)) != 0;
        identity.cmov = identity.baseFamily >= 5 && (featureLeaf[3] & (1 << 15)) != 0;
    }
    return identity;
}

int CpuProbe::Profile_Type(const Identity& identity)
{
    // The game's performance profile expects the original numeric categories.
    if (identity.baseFamily == 0 || identity.baseModel == 0) return CPU_UNKNOWN;
    if (_stricmp(identity.vendor.data(), "AuthenticAMD") == 0) return CPU_AMD;
    if (_stricmp(identity.vendor.data(), "CyrixInstead") == 0) return CPU_CYRIX;

    switch (identity.baseFamily) {
    case 4:
        return CPU_486;
    case 5:
        return CPU_PENTIUM;
    case 6:
        switch (identity.baseModel) {
        case 3:
        case 5:
            return CPU_PII;
        case 6:
            return CPU_CELERON;
        case 7:
        case 8:
        case 10:
            return CPU_PIII;
        default:
            return CPU_PPRO;
        }
    default:
        return CPU_PIV;
    }
}

namespace {

struct ProcessorInfo {
    CpuProbe::Identity identity;
    std::array<char, 49> brand{};
};

ProcessorInfo Read_Processor_Info()
{
    CpuProbe::Registers vendorLeaf{}, featureLeaf{};
    __cpuid(vendorLeaf.data(), 0);
    if (vendorLeaf[0] >= 1) __cpuid(featureLeaf.data(), 1);
    ProcessorInfo info{CpuProbe::Decode(vendorLeaf, featureLeaf)};

    constexpr unsigned int extendedLeaf = 0x80000000;
    constexpr unsigned int firstBrandLeaf = 0x80000002;
    constexpr unsigned int lastBrandLeaf = 0x80000004;
    CpuProbe::Registers registers{};
    __cpuid(registers.data(), static_cast<int>(extendedLeaf));
    if (static_cast<unsigned int>(registers[0]) >= lastBrandLeaf) {
        for (unsigned int leaf = firstBrandLeaf; leaf <= lastBrandLeaf; ++leaf) {
            __cpuid(registers.data(), static_cast<int>(leaf));
            const auto offset = (leaf - firstBrandLeaf) * sizeof(registers);
            std::memcpy(info.brand.data() + offset, registers.data(), sizeof(registers));
        }
        auto length = std::strlen(info.brand.data());
        while (length > 0 && info.brand[length - 1] == ' ') --length;
        info.brand[length] = '\0';
    }
    return info;
}

const ProcessorInfo& Processor_Info()
{
    static const auto info = Read_Processor_Info();
    return info;
}

} // namespace

// The shared statistics code reads this C-linkage byte directly.
extern "C" {
char CPUType = static_cast<char>(Processor_Info().identity.baseFamily);
}

extern "C" bool __cdecl Detect_MMX_Availability()
{
    return Processor_Info().identity.mmx;
}

extern "C" bool __cdecl Detect_CMOV_Availability()
{
    return Processor_Info().identity.cmov;
}

void Get_CPU_Type(int& cpu_type, bool& mmx, char* vendor_id, int vendor_id_length)
{
    const auto& identity = Processor_Info().identity;
    cpu_type = identity.baseFamily;
    mmx = identity.mmx;
    if (vendor_id && vendor_id_length > 0) {
        const auto length = std::min(std::strlen(identity.vendor.data()),
            static_cast<std::size_t>(vendor_id_length - 1));
        std::memcpy(vendor_id, identity.vendor.data(), length);
        vendor_id[length] = '\0';
    }
}

int FUN_004E6190()
{
    return CpuProbe::Profile_Type(Processor_Info().identity);
}

const char* Get_CPU_Type_Name()
{
    const auto& info = Processor_Info();
    const auto* brand = info.brand.data() + std::strspn(info.brand.data(), " ");
    if (*brand) return brand;

    return info.identity.vendor[0] ? info.identity.vendor.data() : "Unknown";
}
