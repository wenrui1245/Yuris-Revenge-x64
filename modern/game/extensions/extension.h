// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

#define YR_EXTENSION_ABI_V1 1u
#define YR_EXTENSION_QUERY_EXPORT "YR_Extension_Query"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct YR_ExtensionHostV1 {
    uint32_t struct_size;
    uint32_t abi_version;
    void* log_context;
    void (__cdecl *log)(void* log_context, const char* message);
} YR_ExtensionHostV1;

typedef struct YR_ExtensionApiV1 {
    uint32_t struct_size;
    uint32_t abi_version;
    // Return 0 on success. On failure, release any state created during start.
    int32_t (__cdecl *start)(const YR_ExtensionHostV1* host, void** state);
    void (__cdecl *stop)(void* state);
    // Optional. Called on the game thread after offline simulation logic.
    void (__cdecl *after_logic)(void* state, uint32_t frame);
} YR_ExtensionApiV1;

// The returned table must remain valid until the extension is unloaded.
typedef const YR_ExtensionApiV1* (__cdecl *YR_ExtensionQuery)(uint32_t abi_version);

#ifdef __cplusplus
}
#endif
