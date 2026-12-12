// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 Yuri's Revenge x64 contributors
#include "always.h"
#include "geometry.h"
#include "builtype.h"
#include "ccini.h"
#include "cell.h"
#include "map.h"
#include "persiststream.h"
#include "crc.h"
#include "sun.h"
#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

namespace {
bool ValidOffset(int x, int y)
{
    return x > -int(MAP_CELL_W) && x < int(MAP_CELL_W)
        && y > -int(MAP_CELL_H) && y < int(MAP_CELL_H);
}

bool Earlier(Cell a, Cell b)
{
    return a.Y < b.Y || (a.Y == b.Y && a.X < b.X);
}

Cell ReadOffset(CCINIClass const &art, char const *image, char const *prefix, int i)
{
    char key[48], value[64], extra;
    std::snprintf(key, sizeof(key), "%s.%d", prefix, i);
    int x, y;
    if (art.Get_String(image, key, "", value, sizeof(value)) &&
        std::sscanf(value, " %d , %d %c", &x, &y, &extra) == 2 && ValidOffset(x, y))
        return Cell(x, y);
    return REFRESH_EOL;
}
}

struct BuildingTypeClass::FoundationData {
    int Width, Height;
    std::vector<Cell> Cells, Outline, Cover;
    int Checksum;
    double Zoom = -1.0;
    DynamicVectorClass<Point2D> Pixels;

    void Bind(BuildingTypeClass &type)
    {
        // Cover extends north-west. In row order each diagonal needs only its
        // last endpoint; overlapping shadows increment each map cell once.
        if (type.CanHideThings) {
            Cover.reserve(Cells.size());
            int last[2 * (MAP_CELL_W + MAP_CELL_H)];
            std::fill_n(last, ARRAY_SIZE(last), -2 * int(MAP_CELL_H));
            int depth = type.OccupyHeight <= 2 ? 1 : (std::min)(type.OccupyHeight - 1, int(MAP_CELL_H));
            for (Cell c : Cells) {
                int &previous = last[c.X - c.Y + MAP_CELL_W + MAP_CELL_H];
                int n = (std::min)(depth, c.Y - previous);
                for (int k = 0; k < n; ++k) Cover.emplace_back(c.X - k, c.Y - k);
                previous = c.Y;
            }
            // Legacy field names are reversed by the art reader.
            for (auto p : type.RemoveOccupy) {
                if (ValidOffset(p.X, p.Y) &&
                    std::find(Cover.begin(), Cover.end(), Cell(p.X, p.Y)) == Cover.end())
                    Cover.emplace_back(p.X, p.Y);
            }
            for (auto p : type.AddOccupy)
                if (ValidOffset(p.X, p.Y))
                    Cover.erase(std::remove(Cover.begin(), Cover.end(), Cell(p.X, p.Y)), Cover.end());
        }
        Cells.push_back(REFRESH_EOL);
        Outline.push_back(REFRESH_EOL);
        CRCEngine crc;
        crc(Width);
        crc(Height);
        crc(int(Cells.size()));
        crc(Cells.data(), int(Cells.size() * sizeof(Cell)));
        crc(Outline.data(), int(Outline.size() * sizeof(Cell)));
        Checksum = crc();
        type.Size = BSIZE_11; // Always a valid native table index.
        type.OccupyList = Cells.data();
        type.ExitList = Outline.data();
        type.CustomFoundation = this;
    }
};

void BuildingTypeClass::Clear_Foundation()
{
    delete CustomFoundation;
    CustomFoundation = nullptr;
    if (unsigned(Size) >= BSIZE_COUNT) Size = BSIZE_11;
    OccupyList = OccupyLists[Size];
    ExitList = ExitLists[Size];
}

void BuildingTypeClass::Read_Foundation(CCINIClass const &art, char const *image, char const *id)
{
    char name[32];
    art.Get_String(image, "Foundation", "", name, sizeof(name));
    if (strcmpi(name, "Custom") != 0) {
        Size = art.Get_BSizeType(image, "Foundation", Size);
        BSizeType overrideSize = art.Get_BSizeType(id, "Foundation", Size);
        if (overrideSize != 0) Size = overrideSize;
        Clear_Foundation();
        return;
    }

    Size = BSIZE_11;
    Clear_Foundation();
    int width = art.Get_Int(image, "Foundation.X", 0);
    int height = art.Get_Int(image, "Foundation.Y", 0);
    int length = art.Get_Int(image, "FoundationOutline.Length", 0);
    if (width < 1 || width > MAP_CELL_W || height < 1 || height > MAP_CELL_H ||
        length < 0 || length > MAP_CELL_TOTAL) return;

    auto data = std::make_unique<FoundationData>();
    data->Width = width;
    data->Height = height;
    data->Cells.reserve((std::min)(width * height, 128) + 1);
    for (int i = 0; i < width * height; ++i) {
        Cell c = ReadOffset(art, image, "Foundation", i);
        if (c == REFRESH_EOL) break;
        data->Cells.push_back(c);
    }
    auto &cells = data->Cells;
    if (cells.empty()) return;
    std::sort(cells.begin(), cells.end(), Earlier);
    cells.erase(std::unique(cells.begin(), cells.end()), cells.end());

    // Outline indices have meaning (vehicle factories use index 10).
    data->Outline.reserve((std::max)(10, length) + 1);
    data->Outline.resize((std::max)(10, length), REFRESH_EOL);
    for (int i = 0; i < length; ++i)
        data->Outline[i] = ReadOffset(art, image, "FoundationOutline", i);
    data->Bind(*this);
    data.release();
}

int BuildingTypeClass::Custom_Width() const { return CustomFoundation->Width; }
int BuildingTypeClass::Custom_Height() const { return CustomFoundation->Height; }

bool BuildingTypeClass::Same_Foundation(BuildingTypeClass const &other) const
{
    if (!CustomFoundation || !other.CustomFoundation)
        return Size == other.Size && CustomFoundation == other.CustomFoundation;
    return this == &other || (Width() == other.Width() && Height() == other.Height() &&
        CustomFoundation->Cells == other.CustomFoundation->Cells);
}

void BuildingTypeClass::Foundation_CRC(CRCEngine &crc) const
{
    if (CustomFoundation) crc(CustomFoundation->Checksum);
}

void BuildingTypeClass::Apply_Foundation_Cover(MapClass &map, Cell origin, bool add) const
{
    for (Cell offset : CustomFoundation->Cover) {
        Cell c = origin + offset;
        if (unsigned(c.X) >= MAP_CELL_W || unsigned(c.Y) >= MAP_CELL_H) continue;
        int index = c.X + c.Y * MAP_CELL_W;
        if (index >= map.Array.Length() || !map.Array[index]) continue;
        auto &count = map.Array[index]->OccupyHeightsCoveringMe;
        if (add) ++count;
        else if (count) --count;
    }
}

DynamicVectorClass<Point2D> const &BuildingTypeClass::Foundation_Radar(double zoom) const
{
    auto &data = *CustomFoundation;
    if (data.Zoom != zoom) {
        // Same pixel diamond as RadarClass::Compute_Foundations, cached per
        // type and zoom so changing scale needs no building registry scan.
        // RadarClass fits the entire map to 140x108. A footprint larger
        // than the map must not allocate a full off-screen pixel surface.
        auto extent = [zoom](int cells) {
            double scaled = (std::min)(double(MAP_CELL_W), cells * zoom + 0.5);
            return (std::max)(cells == 1 ? 1 : 2, int((std::max)(0.0, scaled)));
        };
        int w = extent(data.Width), h = extent(data.Height);
        data.Pixels.Clear();
        data.Zoom = -1.0;
        if (!data.Pixels.Resize(2 * w * h - w - h + 1)) return data.Pixels;
        for (int y = 0; y < w + h - 1; ++y)
            for (int x = (std::max)(-y, y - 2 * h + 2); x <= (std::min)(y, 2 * w - y - 2); ++x)
                data.Pixels.Add(Point2D(x, y));
        data.Zoom = zoom;
    }
    return data.Pixels;
}

HRESULT BuildingTypeClass::Save_Foundation(IStream *stream) const
{
    auto data = CustomFoundation;
    int width = data ? data->Width : 0;
    HRESULT hr = Write_Exact(stream, &width, sizeof(width));
    if (FAILED(hr) || !data) return hr;
    int sizes[] = {data->Height, int(data->Cells.size()) - 1, int(data->Outline.size()) - 1};
    if (FAILED(hr = Write_Exact(stream, sizes, sizeof(sizes)))) return hr;
    if (FAILED(hr = Write_Exact(stream, data->Cells.data(), ULONG(sizes[1] * sizeof(Cell))))) return hr;
    return Write_Exact(stream, data->Outline.data(), ULONG(sizes[2] * sizeof(Cell)));
}

HRESULT BuildingTypeClass::Load_Foundation(IStream *stream)
{
    bool validSize = unsigned(Size) < BSIZE_COUNT;
    Clear_Foundation();
    int width;
    HRESULT hr = Read_Exact(stream, &width, sizeof(width));
    if (FAILED(hr)) return hr;
    if (!validSize || width < 0 || width > MAP_CELL_W) return STG_E_INVALIDHEADER;
    if (!width) return S_OK;
    int sizes[3];
    if (FAILED(hr = Read_Exact(stream, sizes, sizeof(sizes)))) return hr;
    int height = sizes[0], count = sizes[1], length = sizes[2];
    if (height < 1 || height > MAP_CELL_H || count < 1 || count > width * height ||
        length < 10 || length > MAP_CELL_TOTAL) return STG_E_INVALIDHEADER;
    try {
        auto data = std::make_unique<FoundationData>();
        data->Width = width;
        data->Height = height;
        data->Cells.reserve(count + 1);
        data->Outline.reserve(length + 1);
        data->Cells.resize(count);
        data->Outline.resize(length);
        if (FAILED(hr = Read_Exact(stream, data->Cells.data(), ULONG(count * sizeof(Cell))))) return hr;
        if (FAILED(hr = Read_Exact(stream, data->Outline.data(), ULONG(length * sizeof(Cell))))) return hr;
        for (int i = 0; i < count; ++i) {
            Cell c = data->Cells[i];
            if (!ValidOffset(c.X, c.Y) || (i && !Earlier(data->Cells[i - 1], c)))
                return STG_E_INVALIDHEADER;
        }
        for (Cell c : data->Outline)
            if (c != REFRESH_EOL && !ValidOffset(c.X, c.Y)) return STG_E_INVALIDHEADER;
        data->Bind(*this);
        data.release();
        return S_OK;
    } catch (std::bad_alloc const &) { return E_OUTOFMEMORY; }
}
