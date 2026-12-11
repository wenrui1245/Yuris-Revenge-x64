// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "always.h"
#include "abuffer.h"
#include "alphalighting.h"
#include "blit.h"
#include "bsurface.h"
#include "coord.h"
#include "draw.h"
#include "dsurface.h"
#include "filesystem.h"
#include "iso_extra_blit.h"
#include "isotileset.h"
#include "msanim.h"
#include "shapeset.h"
#include "shroud_blit.h"
#include "vector.h"
#include "zbuffer.h"

#include "isotype.hh"
#include "overlay.hh"

#include <array>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <windows.h>

// Game ownership, resource access and cell enumeration for the standalone
// fixture. The extracted pass bodies operate on real surface and ring buffers.
class ConvertClass {
public:
    const Blitter *BridgeBlitter = nullptr;

    void Set_Remap(const unsigned char *) {}
    const Blitter *Blitter_From_Flags(ShapeFlags_Type) const { return BridgeBlitter; }
    const RLEBlitter *RLEBlitter_From_Flags(ShapeFlags_Type) const { return nullptr; }
};

class LightConvertClass : public ConvertClass {
public:
    explicit LightConvertClass(unsigned short *translator, int levels = 3)
        : IntensityLevels(levels), IntensityTranslator(translator) {}

    const int IntensityLevels;
    unsigned short *IntensityTranslator;
};

class IsometricTileTypeClass {
public:
    explicit IsometricTileTypeClass(const IsoTileSet &image) : image(image) {}
    const void *Get_Image_Data() const { return &image; }
    IsometricTileTypeClass *Next_Tile_From_Set(int variation)
    {
        if (variation) std::abort();
        return this;
    }
    void Draw_Tile(LightConvertClass *, int, Surface &, int, int, Rect, int, int,
        bool, int, bool, bool, bool, signed int) const;

private:
    const IsoTileSet &image;
};

// The off-screen software fixture does not initialize a display device.
inline unsigned short DSurface::HalfbrightMask = 0x7bef;

struct FixtureRules { bool IsBlendedFog = false; };
struct FixtureScenario { struct { bool IsFogOfWar = false; } Special; };
struct FixturePlayer { bool IsDefeated = false; };
struct FixtureMap { int Redraws = 0; };

struct OverlayTypeClass {
    const SHPStruct *Image;
    const void *Get_Image_Data() const { return Image; }
};

inline ABuffer *AlphaBuffer = nullptr;
inline AlphaLightingRemapInitClass AlphaLightingRemapInit;
inline Rect TacticalRect(0, 0, 1, 1);
inline Surface *LogicalSurface = nullptr;
inline HWND MainWindow = nullptr;
inline int Frame = 0;
inline FixtureRules TestRules;
inline FixtureRules *Rule = &TestRules;
inline FixtureScenario TestScenario;
inline FixtureScenario *Scen = &TestScenario;
inline FixturePlayer TestPlayer;
inline FixturePlayer *PlayerPtr = &TestPlayer;
inline FixtureMap Map;
inline const SHPStruct *FixtureShroudShape = nullptr;
inline const SHPStruct *FixtureFogShape = nullptr;
inline DynamicVectorClass<IsometricTileTypeClass *> IsometricTileTypes;
inline std::array<OverlayTypeClass *, 256> OverlayTypes{};

inline void const *FileSystem::LoadFile(char const *name, bool)
{
    if (std::strcmp(name, "SHROUD.SHP") == 0) return FixtureShroudShape;
    if (std::strcmp(name, "FOG.SHP") == 0) return FixtureFogShape;
    std::abort();
}

// The fixture has an ordinary non-rail bridge. The extracted cell method
// supplies its bridge and height corrections after this overlay-type offset.
inline Point2D Overlay_Draw_Offset(OverlayType) { return Point2D(0, 0); }
inline void FUN_004068E0(char const *, ...) { std::abort(); }

// Same whole-cell snap as inline.h, isolated from its world global declarations.
inline Coord Coord_Whole(const Coord &coord)
{
    return Coord(coord.X / CELL_LEPTON_W * CELL_LEPTON_W,
        coord.Y / CELL_LEPTON_H * CELL_LEPTON_H, coord.Z);
}

class CellClass {
public:
    Cell CellID{0, 0};
    IsometricTileType ITType = ISOTILE_NONE;
    int SubTile = 0;
    int Height = 0;
    OverlayType Overlay = OVERLAY_NONE;
    unsigned char OverlayData = 0;
    bool IsBridgeDeck = false;
    LightConvertClass *Drawer = nullptr;
    int AltBrightness = 1000;
    int TileBrightness = 1000;
    int LastBridgeDrawFrame = -1;
    int LastBridgeDrawRedraws = -1;
    Rect LastBridgeDrawRect{0, 0, 0, 0};
    int ShadowFrame = 0;
    int FogFrame = 0;

    Coord Cell_Coord() const { return CellID.As_Coord(); }
    Cell Fetch_CellID() const { return CellID; }
    int GetLevel() const { return Height + (IsBridgeDeck ? BRIDGE_CELL_HEIGHT : 0); }
    void Init_Drawer() { std::abort(); }
    void Wipe_Depth(const Point2D &, const Rect &) { std::abort(); }

    Rect Cell_Render_Rect(bool include_full_extra_bounds = true) const;
    Point2D Overlay_Draw_Offset() const;
    void Draw_Fog_Shape(const Point2D &, const Rect &, int);
    void Draw_Shroud_And_Fog(const Point2D &, const Rect &);
    void Draw_Shroud_Or_Fog_Shape(const Point2D &, const Rect &, int);
    void Draw_Overlay(const Point2D &, const Rect &);
};

struct DirtyAreaStruct {
    Rect Area;
    bool IsToRefreshShroud;

    bool operator==(const DirtyAreaStruct &other) const
    {
        return Area == other.Area && IsToRefreshShroud == other.IsToRefreshShroud;
    }
};

class AlphaShapeClass {
public:
    static void Draw_In_Area(const Point2D &, const Rect &) {}
};

class Tactical {
public:
    Point2D ScreenOrigin{0, 0};
    int ShroudFrame = 0;
    int FogFrame = 0;
    std::vector<CellClass *> Cells;
    std::array<CellClass *, 8> CellRedraw{};
    int CellRedrawCount = 0;
    DynamicVectorClass<DirtyAreaStruct> DirtyAreas;

    int Cell_Shadow(const Cell &, bool fog) const { return fog ? FogFrame : ShroudFrame; }

    bool Coord_To_Pixel(const Coord &coord, Point2D &pixel) const
    {
        pixel = Point2D((coord.X * 30 - coord.Y * 30) / 256,
            (coord.X * 15 + coord.Y * 15) / 256) - ScreenOrigin;
        return true;
    }

    void Draw_Shroud(const Rect &area)
    {
        for (auto *cell : Cells) {
            Point2D pixel;
            Coord_To_Pixel(Coord_Whole(cell->CellID), pixel);
            pixel.X -= 30;
            const Rect cellRect(pixel.X, TacticalRect.Y + pixel.Y, 60, 30);
            const Rect visible = Intersect(TacticalRect, Intersect(cellRect, area));
            if (MainWindow && visible.Is_Valid()) {
                cell->Draw_Shroud_And_Fog(pixel + TacticalRect.Top_Left(), visible);
            }
        }
    }

    void DrawFixtureBackground(Rect xpanrect, Rect ypanrect, Rect bounds, bool fullredraw, int xoffset, int yoffset);
    void Draw_Tiles(const Rect &area, const Rect &clip);
    void Draw_Tiles(const Cell &cell, const Rect &clip);
    void Draw_Overlays(const Rect &area);
    void Wipe_Depth(bool fullredraw, int xoffset, int yoffset, const Rect &bounds);
    void Render_Shroud(const Rect &xpanrect, const Rect &ypanrect, const Rect &bounds, bool fullredraw);
    void Render_Tiles(const Rect &xpanrect, const Rect &ypanrect, bool fullredraw);
    void Render_Fogged_Objects(const Rect &xpanrect, const Rect &ypanrect, bool fullredraw);
    void Render_Overlays(const Rect &xpanrect, const Rect &ypanrect, bool fullredraw);
    void Render_Terrain(const Rect &xpanrect, const Rect &ypanrect, bool fullredraw);
    void Render_Tile_Shadows(const Rect &xpanrect, const Rect &ypanrect, bool fullredraw);
    void Render_Buildings(const Rect &xpanrect, const Rect &ypanrect, bool fullredraw);
};

inline Tactical *TacticalMap = nullptr;
