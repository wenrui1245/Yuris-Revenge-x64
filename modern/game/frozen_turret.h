// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "rect.h"
#include <vector>

class BuildingClass;
class ConvertClass;
class Matrix3D;
struct VoxelDataStruct;

namespace YR::Display {
// Owned by a single fog record. Never retain a building, palette or cache pointer.
struct FrozenTurret {
	struct Part {
		Rect bounds;
		int z, brightness;
		unsigned short tint;
		std::vector<unsigned char> pixels;
	};
	std::vector<Part> parts;
	void Capture(const BuildingClass& building, const VoxelDataStruct& data, int frame,
		Point2D offset, const Matrix3D& matrix, int brightness, unsigned short tint);
	void Paint(ConvertClass& converter, Point2D anchor, const Rect& clip) const;
	HRESULT Save(IStream* stream) const;
	HRESULT Load(IStream* stream);
};
}
