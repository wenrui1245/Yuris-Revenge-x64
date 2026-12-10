// SPDX-License-Identifier: GPL-3.0-or-later
#include "cpu_probe.h"
#include "getcpu.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <intrin.h>

int FUN_004E6190();
const char* Get_CPU_Type_Name();

namespace {

bool Check_Profiles()
{
    const CpuProbe::Registers intel = {1, 0x756e6547, 0x6c65746e, 0x49656e69};
    const CpuProbe::Registers amd = {1, 0x68747541, 0x444d4163, 0x69746e65};
    const CpuProbe::Registers cyrix = {1, 0x69727943, 0x64616574, 0x736e4978};
    constexpr int features = (1 << 23) | (1 << 15);
    const auto modern = CpuProbe::Decode(amd, {0xA60F12, 0, 0, features});
    const auto onlyCmov = CpuProbe::Decode(intel, {0x0510, 0, 0, 1 << 15});
    const auto onlyMmx = CpuProbe::Decode(intel, {0x0660, 0, 0, 1 << 23});
    auto vendorOnly = intel;
    vendorOnly[0] = 0;
    const auto noFeatureLeaf = CpuProbe::Decode(vendorOnly, {0x0670, 0, 0, features});
    const auto older = CpuProbe::Decode(intel, {0x0410, 0, 0, features});
    const auto cyrixIdentity = CpuProbe::Decode(cyrix, {0x0510, 0, 0, 0});
    return std::strcmp(modern.vendor.data(), "AuthenticAMD") == 0
        && modern.baseFamily == 15 && modern.baseModel == 1 && modern.mmx && modern.cmov
        && CpuProbe::Profile_Type(modern) == CPU_AMD
        && std::strcmp(noFeatureLeaf.vendor.data(), "GenuineIntel") == 0
        && noFeatureLeaf.baseFamily == 4 && !noFeatureLeaf.mmx && !noFeatureLeaf.cmov
        && CpuProbe::Profile_Type(noFeatureLeaf) == CPU_UNKNOWN
        && !older.mmx && !older.cmov && CpuProbe::Profile_Type(older) == CPU_486
        && !onlyCmov.mmx && onlyCmov.cmov && CpuProbe::Profile_Type(onlyCmov) == CPU_PENTIUM
        && onlyMmx.mmx && !onlyMmx.cmov && CpuProbe::Profile_Type(onlyMmx) == CPU_CELERON
        && CpuProbe::Profile_Type(cyrixIdentity) == CPU_CYRIX
        && CpuProbe::Profile_Type(CpuProbe::Decode(intel, {0x0650, 0, 0, features})) == CPU_PII
        && CpuProbe::Profile_Type(CpuProbe::Decode(intel, {0x0680, 0, 0, features})) == CPU_PIII
        && CpuProbe::Profile_Type(CpuProbe::Decode(intel, {0x0610, 0, 0, features})) == CPU_PPRO
        && CpuProbe::Profile_Type(CpuProbe::Decode(intel, {0x0F20, 0, 0, features})) == CPU_PIV;
}

bool Check_Engine_Entry_Points()
{
    CpuProbe::Registers vendorLeaf{}, featureLeaf{};
    __cpuid(vendorLeaf.data(), 0);
    if (vendorLeaf[0] >= 1) __cpuid(featureLeaf.data(), 1);
    const auto expected = CpuProbe::Decode(vendorLeaf, featureLeaf);

    int family = -1;
    bool mmx = false;
    std::array<char, 13> vendor;
    vendor.fill('!');
    Get_CPU_Type(family, mmx, vendor.data(), static_cast<int>(vendor.size()));
    if (vendor != expected.vendor || family != expected.baseFamily || CPUType != family
        || mmx != expected.mmx || Detect_MMX_Availability() != expected.mmx
        || Detect_CMOV_Availability() != expected.cmov
        || FUN_004E6190() != CpuProbe::Profile_Type(expected)) return false;

    char shortVendor[] = {'!', '!', '!', '!'};
    Get_CPU_Type(family, mmx, shortVendor, 3);
    if (shortVendor[2] != '\0' || shortVendor[3] != '!'
        || std::strncmp(shortVendor, vendor.data(), 2) != 0) return false;

    char singleByte[] = {'!', '!'};
    Get_CPU_Type(family, mmx, singleByte, 1);
    Get_CPU_Type(family, mmx, singleByte + 1, 0);
    Get_CPU_Type(family, mmx, singleByte + 1, -1);
    Get_CPU_Type(family, mmx, nullptr, 13);
    if (singleByte[0] != '\0' || singleByte[1] != '!') return false;

    const auto* name = Get_CPU_Type_Name();
    const auto nameLength = std::strlen(name);
    if (nameLength == 0 || nameLength > 48 || name[0] == ' ' || name[nameLength - 1] == ' ') return false;
    std::printf("CPU identification checks passed (%s, %s, base family %d).\n",
        name, vendor.data(), family);
    return true;
}

} // namespace

int main()
{
    if (!Check_Profiles()) {
        std::fputs("CPUID decoding or profile classification failed.\n", stderr);
        return 1;
    }
    if (!Check_Engine_Entry_Points()) {
        std::fputs("The CPU identification entry points returned unexpected results.\n", stderr);
        return 1;
    }
    return 0;
}
