// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#define IDC_HK_SEARCH 30464
#define IDC_HK_SEARCH_CLEAR 30465
#define IDC_HK_CHANGED 30466
#define IDC_HK_SHARED 30467
#define IDC_HK_CLEAR 30468
#define IDC_HK_RESET_ONE 30469
#define IDC_HK_APPLY 30470
#define IDC_HK_STATUS 30471
#define IDC_HK_TITLE 30472
#define IDC_HK_DEFAULT 30473
#define IDC_HK_HINT 30474
#define IDC_HK_SEARCH_LABEL 30475
#define IDC_HK_KEY_LABEL 30476
#define IDC_HK_CATEGORY_LABEL 30477
#define IDC_HK_COMMAND_LABEL 30478
#define IDC_HK_BACK 1670

#ifdef __cplusplus
#include <windows.h>
#include "../../src/resources/resource_ids.h"
namespace YR::Input {
constexpr bool Hotkey_Content_Button(int id) {
    switch (id) {
    case IDC_KEY_HOTKEY: case IDC_KEY_RESET_ALL: case IDC_HK_SEARCH_CLEAR:
    case IDC_HK_CLEAR: case IDC_HK_RESET_ONE: case IDC_HK_APPLY: case IDOK: return true;
    default: return false;
    }
}
}
#endif
