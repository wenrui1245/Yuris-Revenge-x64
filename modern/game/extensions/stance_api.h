// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "yrpp_a_api.h"
#define YR_STANCE_SERVICE "yr.techno.stance"
#ifdef __cplusplus
extern "C" {
#endif
#pragma pack(push,8)
typedef struct YR_StanceV1 {
    uint32_t struct_size,abi_version;
    // Local selected, owned actors only. mode 1 aggressive or 2 cease-fire.
    // Returns desired group state 0/1, or -1 when no eligible selection.
    int32_t (__cdecl *selection)(int32_t mode);
    // Synchronized module token; expected owner is revalidated immediately.
    int32_t (__cdecl *apply)(uint64_t,const YR_TechnoRefV1*,int32_t owner,int32_t mode,int32_t desired);
    int32_t (__cdecl *read)(const YR_TechnoRefV1*); // override bits << 2 | active bits, -1 expired
} YR_StanceV1;
// Optional V1 tail. Local prompts use synthetic keys outside the WWKey range.
// Each order snapshots the exact member and its controlling selection root.
// No addresses, local registration numbers or translated text on the wire.
// The two earlier hosts assigned 0x10003 to different actions. Never emit
// it from the combined host, even with an older extension loaded.
enum { YR_INPUT_AGGRESSIVE=0x10002, YR_INPUT_AGGRESSIVE_BUTTON=0x10004, YR_INPUT_CEASE_FIRE=0x10005 };
typedef struct YR_StanceOrderV1 {
    int32_t root,root_owner,member,member_owner,seat,desired;
} YR_StanceOrderV1;
typedef struct YR_StanceCommandsV1 {
    YR_StanceV1 base;
    int32_t (__cdecl *post)(uint32_t event,int32_t mode,int32_t single);
    int32_t (__cdecl *apply_order)(uint64_t token,int32_t sender,int32_t mode,const YR_StanceOrderV1*);
    int32_t (__cdecl *inspect)(const YR_TechnoRefV1*); // own stance including defaults, -1 expired
} YR_StanceCommandsV1;
#pragma pack(pop)
#ifdef __cplusplus
}
#endif
