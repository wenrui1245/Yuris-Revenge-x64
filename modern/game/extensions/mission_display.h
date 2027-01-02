// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "counter_policy.h"
#define YR_MISSION_DISPLAY_SERVICE "yr.mission.display"
#pragma pack(push,8)
typedef struct YR_MissionPageV1 {
    int32_t x,y,rows,count,remaining,done,required;
    uint16_t text[32][96];
} YR_MissionPageV1;
typedef struct YR_MissionDisplayV1 {
    uint32_t struct_size;
    // All pointers expire on return. Only the local owner's read-only
    // counter accessor, frame and available credits are populated.
    int32_t (__cdecl *page)(const YR_CounterEventV1*,YR_MissionPageV1*);
} YR_MissionDisplayV1;
// Optional, append-only HUD queries. No objectives or private balances
// cross house boundaries. Timers expose only slot, objective categories and deadline.
typedef struct YR_TaskTimeV1 { int32_t id,remaining; wchar_t summary[48]; } YR_TaskTimeV1;
typedef struct YR_TaskTimesV1 { int32_t count; YR_TaskTimeV1 items[64]; } YR_TaskTimesV1;
typedef struct YR_LoanPageV1 {
    int64_t debt;
    int32_t dx,dy,x,y,rows,pages;
    wchar_t text[32][128];
    uint32_t colors[32];
} YR_LoanPageV1;
typedef struct YR_MissionHudV1 {
    YR_MissionDisplayV1 base;
    // Returns capacity, or first visible task index when count is positive.
    int32_t (__cdecl *layout)(uint32_t frame,int32_t space,int32_t native_rows,int32_t count);
    int32_t (__cdecl *times)(const YR_CounterEventV1*,YR_TaskTimesV1*);
    int32_t (__cdecl *finance)(const YR_CounterEventV1*,int32_t page,int32_t space,YR_LoanPageV1*);
} YR_MissionHudV1;
#pragma pack(pop)
