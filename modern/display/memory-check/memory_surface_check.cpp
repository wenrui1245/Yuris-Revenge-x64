// SPDX-License-Identifier: GPL-3.0-or-later

#include "always.h"
#include "bsurface.h"
#include "dsurface.h"

#include <array>
#include <cstdio>
#include <limits>
#include <memory>

namespace {

using SurfacePtr = std::unique_ptr<DSurface>;
using Pixel = unsigned short;

constexpr Pixel Red = 0xf800, Green = 0x07e0, Blue = 0x001f, White = 0xffff;
constexpr Pixel Gray = 0x8410;

bool Check(bool condition, const char * message)
{
	if (!condition) std::fprintf(stderr, "%s\n", message);
	return condition;
}

template<std::size_t Count>
bool Check_Row(const Surface & surface, int row, const std::array<Pixel, Count> & expected)
{
	auto * pixels = static_cast<const Pixel *>(surface.Lock(Point2D(0, row)));
	if (!pixels) return false;
	const bool matches = std::equal(expected.begin(), expected.end(), pixels);
	return surface.Unlock() && matches;
}

bool Check_Locks()
{
	const int large = (std::numeric_limits<int>::max)();
	if (!Check(!DSurface::Create_Memory_Surface(0, 1) && !DSurface::Create_Memory_Surface(3, -1)
		&& !DSurface::Create_Memory_Surface(large, large), "invalid surface dimensions were accepted")) return false;

	SurfacePtr surface(DSurface::Create_Memory_Surface(5, 3));
	if (!Check(surface && surface->Stride() == 10 && surface->Bytes_Per_Pixel() == 2,
		"odd-width RGB565 surface geometry is incorrect")) return false;
	if (!Check(!surface->Is_Direct_Draw() && !surface->Get_DD_Surface() && !surface->In_Video_Ram()
		&& !surface->Uses_Window_Presentation() && !surface->GetDC() && !surface->Is_Lost()
		&& surface->Can_Blit() && surface->Restore_Check(), "memory surface depends on a native graphics object")) return false;
	if (!Check(!surface->Can_Lock(5, 0) && !surface->Can_Lock(0, 3) && !surface->Can_Lock(-1, 0)
		&& surface->Can_Lock(4, 2) && !surface->Unlock(), "invalid lock or unlock was accepted")) return false;
	if (!Check(Check_Row(*surface, 2, std::array<Pixel, 5>{}), "new RGB565 pixels were not zeroed")) return false;

	auto * pixels = static_cast<Pixel *>(surface->Lock());
	auto * last = static_cast<Pixel *>(surface->Lock(Point2D(4, 2)));
	if (!Check(pixels && last == pixels + 14 && !surface->Lock(Point2D(5, 2)), "nested region lock or pitch is incorrect")) return false;
	*last = White;
	const Rect changed(4, 2, 1, 1);
	return Check(surface->Unlock_Region(&changed) && surface->Is_Locked()
		&& surface->Unlock() && !surface->Is_Locked() && !surface->Unlock()
		&& Check_Row(*surface, 2, std::array<Pixel, 5>{0, 0, 0, 0, White}),
		"nested unlock did not retire exactly one lock");
}

bool Check_Fill_And_Copy()
{
	SurfacePtr dest(DSurface::Create_Memory_Surface(5, 4));
	if (!dest) return false;

	// A fill rectangle is relative to its clip window.
	if (!Check(dest->Fill(Gray) && dest->Fill_Rect(Rect(1, 1, 3, 2), Rect(-1, 0, 3, 2), White)
		&& Check_Row(*dest, 0, std::array<Pixel, 5>{Gray, Gray, Gray, Gray, Gray})
		&& Check_Row(*dest, 1, std::array<Pixel, 5>{Gray, White, White, Gray, Gray})
		&& Check_Row(*dest, 2, std::array<Pixel, 5>{Gray, White, White, Gray, Gray}),
		"fill did not obey clip and surface pitch")) return false;

	std::array<Pixel, 6> source_pixels{Red, 0, Green, 0, Blue, White};
	BSurface source(3, 2, 2, source_pixels.data());
	if (!Check(dest->Blit_From(Rect(1, 1, 3, 2), source, source.Get_Rect(), true)
		&& Check_Row(*dest, 1, std::array<Pixel, 5>{Gray, Red, White, Green, Gray})
		&& Check_Row(*dest, 2, std::array<Pixel, 5>{Gray, White, Blue, White, Gray}),
		"negative space and end-of-row colors did not survive a keyed copy")) return false;
	if (!Check(dest->Blit_From(Rect(4, 2, 3, 2), source, source.Get_Rect())
		&& Check_Row(*dest, 2, std::array<Pixel, 5>{Gray, White, Blue, White, Red})
		&& Check_Row(*dest, 3, std::array<Pixel, 5>{Gray, Gray, Gray, Gray, 0}),
		"clipped opaque copy wrote outside the surviving column")) return false;

	BSurface dest_buffer(3, 1, 2);
	return Check(dest_buffer.Blit_From(Rect(0, 0, 3, 1), *dest, Rect(1, 1, 3, 1))
		&& Check_Row(dest_buffer, 0, std::array<Pixel, 3>{Red, White, Green}),
		"memory DSurface was not readable through an existing software surface");
}

bool Check_Scaling()
{
	SurfacePtr dest(DSurface::Create_Memory_Surface(6, 5));
	if (!dest) return false;
	std::array<Pixel, 4> source_pixels{Red, 0, Blue, White};
	BSurface source(2, 2, 2, source_pixels.data());

	if (!Check(dest->Fill(Gray)
		&& dest->Blit_From(Rect(1, 1, 4, 3), Rect(-1, 0, 4, 4), source, source.Get_Rect(), source.Get_Rect(), true)
		&& Check_Row(*dest, 1, std::array<Pixel, 6>{Gray, Red, Gray, Gray, Gray, Gray})
		&& Check_Row(*dest, 2, std::array<Pixel, 6>{Gray, Red, Gray, Gray, Gray, Gray})
		&& Check_Row(*dest, 3, std::array<Pixel, 6>{Gray, Blue, White, White, Gray, Gray}),
		"clipped scaled blit shifted the sampling origin or lost keyed pixels")) return false;

	if (!Check(dest->Fill(Gray)
		&& dest->Blit_From(dest->Get_Rect(), Rect(0, 0, 4, 2), source, Rect(1, 0, 1, 2), Rect(-1, 0, 2, 2))
		&& Check_Row(*dest, 0, std::array<Pixel, 6>{Gray, Gray, 0, 0, Gray, Gray})
		&& Check_Row(*dest, 1, std::array<Pixel, 6>{Gray, Gray, White, White, Gray, Gray}),
		"clipped source pixels changed the scale of the visible samples")) return false;

	SurfacePtr overlap(DSurface::Create_Memory_Surface(5, 1));
	if (!overlap) return false;
	auto * row = static_cast<Pixel *>(overlap->Lock());
	if (!row) return false;
	row[0] = Red;
	row[1] = Green;
	row[2] = Blue;
	if (!overlap->Unlock()) return false;
	return Check(overlap->Blit_From(Rect(1, 0, 4, 1), *overlap, Rect(0, 0, 3, 1))
		&& Check_Row(*overlap, 0, std::array<Pixel, 5>{Red, Red, Red, Green, Blue}),
		"scaled self-copy sampled overwritten destination pixels");
}

} // namespace

int main()
{
	static_assert(sizeof(void *) == 8);
	if (!Check_Locks() || !Check_Fill_And_Copy() || !Check_Scaling()) return 1;
	std::puts("x64 RGB565 memory surface: creation, nested locks, clipped fill, keyed copy, and scaling passed.");
	return 0;
}
