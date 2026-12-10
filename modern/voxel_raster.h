// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct VoxelFuncArgumentStruct;

// Preserve the symbols used by the original dispatch table.
using VoxelRasterEntry = void __cdecl(VoxelFuncArgumentStruct*);

extern "C" {
    VoxelRasterEntry Draw_Voxel_Regular_Normals_ASM;
    VoxelRasterEntry Draw_Voxel_Reverse_Normals_ASM;
    VoxelRasterEntry Draw_Voxel_Regular_Lighting_Normals_ASM;
    VoxelRasterEntry Draw_Voxel_Reverse_Lighting_Normals_ASM;
    VoxelRasterEntry Draw_Voxel_Regular_ASM;
    VoxelRasterEntry Draw_Voxel_Reverse_ASM;
}
