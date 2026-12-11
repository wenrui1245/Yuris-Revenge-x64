// SPDX-License-Identifier: GPL-3.0-or-later
#include "viewport_shell.h"
#include "blitblit.h"

#include <algorithm>
#include <climits>
#include <utility>
#include <cstdint>
#include <cstdio>

#include "draw_tile_production.inc"
#include "viewport_cell_production.inc"
#include "viewport_shape_production.inc"
#include "viewport_layers_production.inc"

namespace {

const Rect Empty{0, 0, 0, 0};
constexpr int SurfaceWidth = 112, SurfaceHeight = 70, ViewTop = 8;
constexpr unsigned short ClearColor = 0xdead;
constexpr int GroundInk = 21, ExtraInk = 42, DeckInk = 100;
constexpr unsigned char KeepAlpha = 0xfe;

struct ShapeFrame {
    Rect Bounds;
    std::vector<unsigned char> Pixels;
};

struct Shape : SHPStruct {
    Shape(short width, short height, std::vector<ShapeFrame> frames)
        : Frames(std::move(frames))
    {
        Flags = 0;
        Width = width;
        Height = height;
        Count = static_cast<short>(Frames.size());
    }

    std::vector<ShapeFrame> Frames;
};

ShapeFrame SolidFrame(const Rect &bounds, unsigned char ink)
{
    return {bounds, std::vector<unsigned char>(bounds.Width * bounds.Height, ink)};
}

Shape MakeDeck()
{
    auto frame = SolidFrame(Rect(0, 0, 12, 8), DeckInk);
    frame.Pixels[6 * 12 + 6] = 0;
    return Shape(12, 8, {frame, frame, frame});
}

Shape MakeMask()
{
    const auto shroud = SolidFrame(Rect(25, 0, 10, 6), KeepAlpha);
    auto fog = shroud;
    fog.Pixels[1 * 10 + 4] = 64;
    return Shape(60, 30, {shroud, fog});
}

Point2D SparkleAnchor(CellClass *cellptr)
{
    Point2D pixel;
#include "viewport_sparkle_anchor_production.inc"
    return pixel;
}

unsigned short Color(int ink, int shade)
{
    return static_cast<unsigned short>(0x1000 * (shade + 1) + ink);
}

std::vector<unsigned char> MakeTile()
{
    constexpr std::array<std::uint32_t, 5> header{1, 1, 60, 30, 20};
    constexpr int diamondBytes = 900, extraBytes = 8 * 4;
    IsoTileRecord record{};
    record.IsHasZData = true;
    record.IsHasExtraData = true;
    record.X = 3;
    record.Y = 5;
    record.ExtraX = record.X + 61;
    record.ExtraY = record.Y - 4;
    record.ExtraWidth = 8;
    record.ExtraHeight = 4;
    record.ZDataOffset = sizeof(record) + diamondBytes;
    record.ExtraOffset = record.ZDataOffset + diamondBytes;
    record.ExtraZOffset = record.ExtraOffset + extraBytes;
    std::vector<unsigned char> bytes(sizeof(header) + record.ExtraZOffset + extraBytes);
    std::memcpy(bytes.data(), header.data(), sizeof(header));
    auto *image = bytes.data() + sizeof(header);
    std::memcpy(image, &record, sizeof(record));
    std::fill_n(image + sizeof(record), diamondBytes, GroundInk);
    std::fill_n(image + record.ZDataOffset, diamondBytes, 80);
    std::fill_n(image + record.ExtraOffset, extraBytes, ExtraInk);
    std::fill_n(image + record.ExtraZOffset, extraBytes, 80);
    return bytes;
}

} // namespace

SHPStruct::~SHPStruct() = default;
void SHPStruct::Load() { std::abort(); }

Rect SHPStruct::GetFrameBounds(int frame) const
{
    return static_cast<const Shape *>(this)->Frames.at(frame).Bounds;
}

unsigned char *SHPStruct::GetPixels(int frame) const
{
    return const_cast<unsigned char *>(static_cast<const Shape *>(this)->Frames.at(frame).Pixels.data());
}

bool SHPStruct::HasCompression(int) const { return false; }

void Tactical::DrawFixtureBackground(Rect xpanrect, Rect ypanrect, Rect bounds,
    bool fullredraw, int xoffset, int yoffset)
{
#include "viewport_passes_production.inc"
    DirtyAreas.Clear();
}

void Tactical::Draw_Tiles(const Rect &area, const Rect &clip)
{
    for (auto *cell : Cells) {
        if (!Intersect(cell->Cell_Render_Rect(), area).Is_Valid()) continue;
        Point2D pixel;
        Coord_To_Pixel(Coord_Whole(cell->CellID), pixel);
        auto *tile = IsometricTileTypes[cell->ITType];
        tile->Draw_Tile(cell->Drawer, cell->SubTile, *LogicalSurface,
            pixel.X - 30, pixel.Y + TacticalRect.Y - 15 * cell->Height, clip,
            cell->Height, cell->TileBrightness, true, 0, false, false, false, 0);
    }
}

void Tactical::Draw_Tiles(const Cell &, const Rect &) { std::abort(); }

void Tactical::Draw_Overlays(const Rect &area)
{
    const Rect clip = Intersect(TacticalRect, area);
    for (auto *cell : Cells) {
        if (cell->Overlay == OVERLAY_NONE) continue;
        Point2D pixel;
        Coord_To_Pixel(Coord_Whole(cell->CellID), pixel);
        pixel.X -= 30;
        cell->Draw_Overlay(pixel, clip);
    }
}

void Tactical::Render_Fogged_Objects(const Rect &, const Rect &, bool) {}
void Tactical::Render_Terrain(const Rect &, const Rect &, bool) {}
void Tactical::Render_Tile_Shadows(const Rect &, const Rect &, bool) {}
void Tactical::Render_Buildings(const Rect &, const Rect &, bool) {}

namespace {

int failures = 0;

void Check(bool matches, const char *label)
{
    if (!matches) {
        std::fprintf(stderr, "%s\n", label);
        ++failures;
    }
}

struct Viewport {
    Viewport()
    {
        TacticalRect = Rect(0, ViewTop, 104, 60);
        LogicalSurface = &Surface;
        AlphaBuffer = &Alpha;
        DepthBuffer = &Depth;
        TacticalMap = &MapView;
        MainWindow = reinterpret_cast<HWND>(1);
        Scen->Special.IsFogOfWar = true;
        FixtureShroudShape = &Mask;
        FixtureFogShape = &Mask;

        for (int shade = 0; shade < Drawer.IntensityLevels; ++shade) {
            for (int i = 0; i < 256; ++i) Palette[shade * 256 + i] = Color(i, shade);
        }
        Drawer.BridgeBlitter = &Blitter;

        IsometricTileTypes.Add(&Tile);
        OverlayTypes[OVERLAY_BRIDGE1] = &Overlay;
        CellData.CellID = Cell(4, 4);
        CellData.ITType = ISOTILE_FIRST;
        CellData.Overlay = OVERLAY_BRIDGE1;
        CellData.OverlayData = 2;
        CellData.IsBridgeDeck = true;
        CellData.Drawer = &Drawer;
        MapView.Cells.push_back(&CellData);
        MapView.ScreenOrigin = Point2D(-50, 100);
        MapView.FogFrame = 1;
    }

    void Reset(unsigned short alpha = 127)
    {
        Surface.Fill(ClearColor);
        Alpha.Fill(alpha);
        Depth.Fill(0xffff);
        ++Frame;
    }

    void Draw(const Rect &strip = Empty, bool full = true)
    {
        MapView.DrawFixtureBackground(strip, Empty, TacticalRect, full, full ? 0 : -strip.Width, 0);
    }

    unsigned short Pixel(int x, int y)
    {
        auto *pixel = static_cast<unsigned short *>(Surface.Lock(Point2D(x, y)));
        const auto value = *pixel;
        Surface.Unlock();
        return value;
    }

    unsigned short Light(int x, int y)
    {
        return *reinterpret_cast<const unsigned short *>(Alpha.Get_Buffer_Offset(Point2D(x, y - ViewTop)));
    }

    unsigned short Z(int x, int y)
    {
        return *reinterpret_cast<const unsigned short *>(Depth.Get_Buffer_Offset(Point2D(x, y - ViewTop)));
    }

    std::vector<unsigned short> Capture()
    {
        std::vector<unsigned short> pixels;
        for (int y = ViewTop; y < ViewTop + TacticalRect.Height; ++y) {
            for (int x = 0; x < TacticalRect.Width; ++x) {
                pixels.push_back(Pixel(x, y));
                pixels.push_back(Light(x, y));
                pixels.push_back(Z(x, y));
            }
        }
        return pixels;
    }

    void Dirty(const Rect &area, bool shroud)
    {
        MapView.DirtyAreas.Add({area - Point2D(0, ViewTop), shroud});
    }

    BSurface Surface{SurfaceWidth, SurfaceHeight, 2};
    ABuffer Alpha{Rect(0, ViewTop, SurfaceWidth, SurfaceHeight)};
    ZBuffer Depth{Rect(0, ViewTop, SurfaceWidth, SurfaceHeight)};
    std::array<unsigned short, 3 * 256> Palette{};
    BlitTransXlatAlphaZReadWrite<unsigned short> Blitter{Palette.data(), 3};
    LightConvertClass Drawer{Palette.data()};
    Shape Deck = MakeDeck();
    Shape Mask = MakeMask();
    OverlayTypeClass Overlay{&Deck};
    std::vector<unsigned char> TileBytes = MakeTile();
    const IsoTileSet *TileSet = IsoTileSet::From_File_Data(TileBytes.data(), TileBytes.size());
    IsometricTileTypeClass Tile{*TileSet};
    CellClass CellData;
    Tactical MapView;
};

} // namespace

int main()
{
    Viewport view;
    Check(view.CellData.Cell_Render_Rect() == Rect(20, 24, 69, 34),
        "the cell draw bounds must cover the extra to the right and above the diamond");
    Check(SparkleAnchor(&view.CellData) == Point2D(50, 41),
        "sparkles must keep the original horizontal center and upward adjustment");
    view.Reset();
    view.Draw();
    Check(view.Light(49, 29) == 64 && view.Pixel(49, 29) == Color(DeckInk, 0),
        "fog edge must shade the bridge in the first background pass");
    Check(view.Light(50, 29) == 127 && view.Pixel(50, 29) == Color(GroundInk, 1),
        "revealed lower terrain must show through a clear bridge pixel");
    Check(view.Pixel(51, 29) == Color(DeckInk, 1) && view.Z(51, 29) < view.Z(50, 29),
        "revealed bridge must cover lower terrain at a nearer depth");
    Check(view.Pixel(90, 14) == ClearColor && view.Light(90, 14) == 127,
        "first background pass must leave unrelated pixels alone");

    const auto first = view.Capture();
    view.Reset();
    view.Draw();
    Check(view.Capture() == first, "full redraw must repeat color, alpha and depth exactly");

    view.Reset();
    view.Draw(Rect(0, ViewTop, 50, TacticalRect.Height), false);
    view.Dirty(TacticalRect, true);
    view.Draw(Empty, false);
    Check(view.Capture() == first,
        "same-frame strip followed by viewport dirtiness must retain the entire bridge");

    view.Dirty(TacticalRect, true);
    view.Draw(Empty, false);
    Check(view.Capture() == first, "same-frame full dirty redraw must restore the bridge again");

    view.Reset();
    const Rect deckPatch(44, 27, 6, 5);
    view.Dirty(deckPatch, true);
    view.Draw(Empty, false);
    const auto patch = view.Capture();
    view.Dirty(deckPatch, true);
    view.Draw(Empty, false);
    Check(view.Capture() == patch, "same-frame dirty patch must restore bridge depth on every redraw");

    view.Reset(64);
    view.Dirty(Rect(49, 29, 2, 1), true);
    view.Draw(Empty, false);
    Check(view.Light(49, 29) == 64 && view.Light(50, 29) == 127,
        "dirty fog must reapply its edge and restore the transparent pixel to 127");
    Check(view.Light(50, 28) == 64 && view.Light(50, 37) == 64,
        "dirty fog must leave alpha outside the surface-coordinate rectangle alone");

    // In the original camera position the extra begins at the exclusive
    // right edge. The five-pixel pan reveals it with no diamond in the strip.
    view.MapView.ScreenOrigin.X = -73;
    view.Reset();
    view.Draw();
    constexpr int pan = 5;
    const Rect overlap(0, ViewTop, TacticalRect.Width - pan, TacticalRect.Height);
    const Rect strip(overlap.Width, ViewTop, pan, TacticalRect.Height);
    const Rect source = overlap + Point2D(pan, 0);
    Check(view.Surface.Blit_From(overlap, view.Surface, source), "fixture pan must copy the overlapping surface");
    view.Surface.Fill_Rect(strip, ClearColor);
    view.Depth.Pan(pan, 0, 0xffff);
    view.Alpha.Pan(pan, 0, 127);
    view.MapView.ScreenOrigin.X += pan;
    ++Frame;
    view.MapView.DrawFixtureBackground(strip, Empty, overlap, false, -pan, 0);
    const auto panned = view.Capture();
    Check(view.Pixel(99, 24) == Color(ExtraInk, 1) && view.Pixel(104, 24) == ClearColor,
        "scroll strip must include extra-only terrain and clip to the right edge");
    Check(view.Pixel(67, 29) == Color(DeckInk, 0) && view.Pixel(68, 29) == Color(GroundInk, 1),
        "horizontal pan must preserve the shifted fog and bridge layers");

    view.Reset();
    view.Draw();
    Check(view.Capture() == panned, "panned color, alpha and depth must match the same camera drawn from scratch");

    if (failures == 0) std::puts("Viewport terrain, bridge, and fog composition passed");
    return failures ? 1 : 0;
}
