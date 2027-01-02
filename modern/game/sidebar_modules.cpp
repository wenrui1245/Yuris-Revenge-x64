// SPDX-License-Identifier: GPL-3.0-or-later
#include "always.h"
#include "game/sidebar_modules.h"
#include "game/debug_log.h"
#include "game/extensions/archive_file.h"
#include "game/sidebar_scale.h"
#include "game/extensions/yard_ui.h"
#include "game/extensions/extension_ui.h"
#include "game/common_draw.h"
#include "rect.h"
#include "geometry.h"
#include "ccfile.h"
#include "dsurface.h"
#include "draw.h"
#include "convert.h"
#include "_convert.h"
#include "sidebar.h"
#include "scenario.h"
#include "shapeset.h"
#include <cstdio>
#include <cstring>
#include <memory>

namespace YR::Display {
namespace {
std::unique_ptr<DSurface> atlas;
bool customSupports{};
struct Grip {
    bool legacy{};
    bool loaded{};
    std::unique_ptr<DSurface> surface;
    std::vector<unsigned char> bytes;
} grip;
struct Categories {
    std::unique_ptr<DSurface> buttons;
    std::vector<unsigned char> icons[6], progress[6];
    bool loaded{};
};
Categories categories;

enum class ButtonArt { Category, Progress, Toggle, Piece };
using ArtBytes = std::vector<unsigned char>;

// As in x86 AssetZip::NormalizeShape, a scanline with flag 2 stores raw
// pixels (including zero). The renderer expects raw or zero-run frames.
// Only loose/legacy providers need this conversion after package lookup.
bool PrepareFrames(ArtBytes& bytes)
{
    auto word = [&](size_t p) { return unsigned(bytes[p]) | (unsigned(bytes[p+1])<<8); };
    const unsigned count=word(6);
    const size_t first=8+24*count;
    // Check ALL offsets against the unchanged input first. An appended row
    // must not make a later truncated frame appear valid.
    if (!ValidSidebarArt(bytes,true)) return false;
    for (size_t p=8;p<first;p+=24) {
        const unsigned w=word(p+4),h=word(p+6);
        const unsigned flags=word(p+8);
        if (w && h && flags!=2) continue;
        size_t src=word(p+20) | size_t(word(p+22))<<16;
        const size_t offset=bytes.size();
        if (!w || !h) {
            // Empty frames in editor exports draw a single transparent pixel.
            std::memset(bytes.data()+p,0,8);
            bytes[p+4]=bytes[p+6]=1;
            bytes.push_back(0);
        } else {
            for (unsigned row=0;row<h;++row) {
                const size_t dest=bytes.size();
                bytes.resize(dest+w);
                std::memcpy(bytes.data()+dest,bytes.data()+src+2,w);
                src+=2+w;
            }
        }
        bytes[p+8]=0;
        for (int i=0;i<4;++i) bytes[p+20+i]=static_cast<unsigned char>(offset>>(8*i));
    }
    return true;
}

bool LoadArt(const char* name, ArtBytes& bytes, ButtonArt kind, const SidebarPiece* piece=nullptr)
{
    CCFileClass file(name);
    if (!file.Is_Available()) return false;
    const auto reject=[&](const char* reason) {
        if (DebugLog::enabled) DebugLog::Write("sidebar: %s %s",name,reason);
        bytes.clear();
        return false;
    };
    if (!file.Open(FileClass::READ)) return reject("open failed");
    const int length=file.Size();
    if (length<32 || length>65536) return reject("invalid SHP length");
    bytes.resize(length);
    if (file.Read(bytes.data(),length)!=length) return reject("read failed");
    const int width=bytes[2]+256*bytes[3],height=bytes[4]+256*bytes[5],frames=bytes[6]+256*bytes[7];
    if (kind==ButtonArt::Progress) {
        if (width<1 || height<1 || width>32 || height>28) return reject("invalid progress dimensions");
    } else {
        const int w=piece ? piece->width : kind==ButtonArt::Toggle ? 48 : 32;
        const int h=piece ? piece->height : kind==ButtonArt::Toggle ? 20 : 28;
        if (width!=w || height!=h) return reject("wrong dimensions");
        if (frames!=(piece ? 1 : kind==ButtonArt::Toggle ? 4 : 5)) return reject("wrong frame count");
    }
    if (!PrepareFrames(bytes)) return reject("invalid SHP frame data");
    if (DebugLog::enabled) DebugLog::Write("sidebar: loaded %s %dx%d/%d",name,width,height,frames);
    return true;
}

// SidebarModular::LoadModule and SidebarYardSkin::LoadModuleArt search both
// directory names before *either* flat filename. No lookup in the paint loop.
bool LoadModule(int side,const char* folder,const char* leaf,const char* flat,
    ArtBytes& data,ButtonArt kind,const SidebarPiece* piece=nullptr)
{
    data.clear();
    if (side<0) return false;
    char number[16],name[112];
    std::snprintf(number,sizeof number,"%d",side);
    const char* alias=side==0 ? "allied" : side==1 ? "soviet" : side==2 ? "yuri" : nullptr;
    if (kind!=ButtonArt::Piece || GameExtensions::Yard::Layout().enabled) {
        for (const char* faction:{static_cast<const char*>(number),alias}) {
            if (!faction) continue;
            std::snprintf(name,sizeof name,"sidebar/%s/%s/%s.shp",faction,folder,leaf);
            if (LoadArt(name,data,kind,piece)) return true;
        }
    }
    for (const char* faction:{static_cast<const char*>(number),alias}) {
        if (!faction) continue;
        std::snprintf(name,sizeof name,"sidebar_%s_%s.shp",faction,flat);
        if (LoadArt(name,data,kind,piece)) return true;
    }
    if (DebugLog::enabled) DebugLog::Write("sidebar: side=%d missing %s/%s.shp; %s",side,folder,leaf,
        GameExtensions::LooseAssets::resolve ? "no valid loose/package/MIX candidate" : "resource service not mounted");
    return false;
}

void LoadCategories()
{
    static constexpr const char* names[] = {"building","defense","infantry","vehicle","ship","aircraft"};
    const int side=GameExtensions::YardSkin(Scen->PlayerSideIndex);
    for (int i=0;i<6;++i) {
        char filename[64];
        std::snprintf(filename,sizeof filename,"category_%s_button",names[i]);
        LoadModule(side,"categories",names[i],filename,categories.icons[i],ButtonArt::Category);
        if (GameExtensions::Yard::Layout().progress) {
            std::snprintf(filename,sizeof filename,"tab%02dpp.shp",i);
            LoadArt(filename,categories.progress[i],ButtonArt::Progress);
        }
    }
    categories.loaded=true;
}

bool PaintFile(DSurface& surface, const SidebarPiece& piece, int side)
{
    const bool grid=std::strncmp(piece.name,"grid_",5)==0;
    ArtBytes data;
    if (!LoadModule(side,grid ? "grid" : "support",piece.name+(grid ? 5 : 8),piece.name,
        data,ButtonArt::Piece,&piece)) return false;
    Draw_Shape(surface, *GameExtensions::Yard::PanelPalette(), reinterpret_cast<const ShapeSet*>(data.data()), 0,
        Point2D(piece.x, piece.y), surface.Get_Rect(), SHAPE_WIN_REL);
    return true;
}

template<size_t N>
bool PaintGroup(DSurface& surface, const SidebarPiece (&pieces)[N], int side)
{
    for (const auto& piece:pieces)
        if (!PaintFile(surface,piece,side)) return false;
    return true;
}

// Keep the native outer corners, but stop before the curved scroll buttons.
// Build one seamless 60x24 tile per house from the metal beside them.
// Reflecting the short samples needs 24 rows of 15 reads, avoiding both
// per-frame pixel work and a stretched strip with visible vertical streaks.
bool NativeSupports(DSurface& surface)
{
    Draw_Shape(surface, *GameExtensions::Yard::PanelPalette(), GameExtensions::Yard::PanelShape(SidebarClass::SidebarBottomShape), 0,
        Point2D(0, 0), Rect(0, 50, 168, 24), SHAPE_WIN_REL);
    auto* data = static_cast<unsigned char*>(surface.Lock());
    if (!data) return false;
    const int stride = surface.Stride();
    auto row = [&](int y) { return reinterpret_cast<unsigned short*>(data + (50 + y) * stride); };
    unsigned short tile[24][60];
    for (int y = 0; y < 24; ++y) {
        const auto* source = row(3 + y * 13 / 24);
        for (int i = 0; i < 15; ++i) {
            unsigned short color = source[23 + i];
            if (!color) color = source[20] ? source[20] : 0x3186;
            const int shade = (color >> 1) & 0x7bef;
            if (y == 0 || y == 23) color = shade;
            else if (y == 1) color = shade + 0x7bef;
            else if (y >= 20 || y == 4) color = shade + ((shade >> 1) & 0x7bef);
            tile[y][i] = tile[y][29-i] = tile[y][30+i] = tile[y][59-i] = color;
        }
    }
    for (int y = 0; y < 24; ++y) {
        auto* pixels = row(y);
        std::memcpy(pixels + 204, pixels + 144, 24 * sizeof(*pixels));
        std::memcpy(pixels + 24, tile[y], sizeof(tile[y]));
        std::memcpy(pixels + 84, tile[y], sizeof(tile[y]));
        std::memcpy(pixels + 144, tile[y], sizeof(tile[y]));
    }
    surface.Unlock();
    return true;
}
} // namespace

void Reset_Sidebar_Modules() noexcept { atlas.reset(); categories = {}; grip = {}; customSupports = false; }

bool Draw_Sidebar_Grip(DSurface& dst, bool pressed)
{
    if (!Scen || !SidebarDrawer || !GameExtensions::Yard::Layout().overlay) return false;
    if (!grip.loaded) {
        grip.loaded = true;
        const int side = GameExtensions::YardSkin(Scen->PlayerSideIndex);
        if (!LoadModule(side,"controls","toggle","toggle",grip.bytes,ButtonArt::Toggle)) {
            // Original SidebarModular::DrawToggleModule clips SupportLeft.
            grip.legacy=LoadModule(side,"support","left","support_left",grip.bytes,
                ButtonArt::Piece,&SupportPieces[0]);
        }
        if (!grip.bytes.empty()) grip.surface.reset(DSurface::Create_Memory_Surface(48,20));
    }
    if (!grip.surface) return false;
    const auto rect = grip.surface->Get_Rect();
    grip.surface->Fill(0x1063);
    Draw_Shape(*grip.surface,*GameExtensions::Yard::PanelPalette(),
        reinterpret_cast<const ShapeSet*>(grip.bytes.data()),grip.legacy ? 0 : pressed ? 3 : 2,Point2D(0,0),rect,SHAPE_WIN_REL);
    if (grip.legacy && pressed) grip.surface->Draw_Rect(rect,rect,0x9db9);
    return dst.Blit_From({0,0,Sidebar_To_Screen(48),Sidebar_To_Screen(20)},*grip.surface,rect,false,true);
}

bool Sidebar_Custom_Supports(int pitch)
{
    return Sidebar_Module_Atlas(pitch) && customSupports;
}

bool Draw_Sidebar_Categories(DSurface& dst, const BuildGrid& grid, int y)
{
    if (!Scen || !grid.six || !SidebarDrawer || grid.width < 6 || grid.header < 1) return false;
    if (!categories.loaded) LoadCategories();
    if (!categories.buttons) categories.buttons.reset(DSurface::Create_Memory_Surface(192,28));
    if (!categories.buttons) return false;
    auto& target = *categories.buttons;
    const auto& layout = GameExtensions::Yard::Layout();
    auto* colors = GameExtensions::Yard::PanelPalette();
    const auto clip = target.Get_Rect();
    YR::Common::LocalCanvas canvas(&target,clip);
    // All six cells are visible. Draw only on grid changes, never while idle.
    for (int i=0; i<6; ++i) {
        const int x = 32*i;
        const bool available = (grid.available & (1u<<i)) != 0;
        const int frame = !available ? 2 : i == grid.category ? 1 : 0;
        const Rect box(x,0,32,28);
        canvas.Fill(box,frame == 1 ? 0x346b : 0x2126);
        if (!categories.icons[i].empty()) {
            const auto* shape = reinterpret_cast<const ShapeSet*>(categories.icons[i].data());
            canvas.Image(colors,shape,frame,Point2D(x,0));
        } else {
            static const wchar_t* labels[] = {L"B",L"D",L"I",L"V",L"S",L"A"};
            target.Draw_Rect(box,frame == 1 ? 0xff80 : 0x9536);
            canvas.Text(labels[i],Point2D(x+16,7),available ? 0xffff : 0x73ae,TextPrintType(0x142));
        }
        const auto& bytes = categories.progress[i >= 4 && categories.progress[i].empty() ? 3 : i];
        if (grid.stages[i] >= 0 && !bytes.empty()) {
            const auto* shape = reinterpret_cast<const ShapeSet*>(bytes.data());
            canvas.Image(colors,shape,grid.stages[i]*(shape->Get_Count()-1)/54,
                Point2D(x+(32-shape->Get_Width())/2+layout.progressX,28-shape->Get_Height()+layout.progressY));
        }
    }
    return dst.Blit_From({0,y,grid.width,grid.header},target,clip,false,true);
}

DSurface* Sidebar_Module_Atlas(int pitch)
{
    if (atlas) return atlas.get();
    if (!Scen || !SidebarDrawer || !SidebarClass::SidebarMiddleShape || !SidebarClass::SidebarBottomShape)
        return nullptr;
    std::unique_ptr<DSurface> next(DSurface::Create_Memory_Surface(228, 74));
    if (!next) return nullptr;
    const int id = GameExtensions::YardSkin(Scen->PlayerSideIndex);
    const Rect art = next->Get_Rect();
    next->Fill(0);
    if (!PaintGroup(*next, GridPieces, id)) {
        next->Fill_Rect(art, {0, 0, 228, 50}, 0);
        // The second cell has a different outer seam. Move the allowance
        // outside the cells so an interior column never inherits that seam.
        auto slice = [&](int source, int dest, int width) {
            Draw_Shape(*next, *GameExtensions::Yard::PanelPalette(), GameExtensions::Yard::PanelShape(SidebarClass::SidebarMiddleShape), 0,
                Point2D(-source, 0), Rect(dest, 0, width, 50), SHAPE_WIN_REL);
        };
        slice(0, 0, 82);
        slice(22 + pitch, 82, 60);
        slice(142, 142, 26);
    }
    customSupports = PaintGroup(*next, SupportPieces, id);
    if (!customSupports) {
        next->Fill_Rect(art, {0, 50, 228, 24}, 0);
        if (!NativeSupports(*next)) return nullptr;
    }
    atlas = std::move(next);
    return atlas.get();
}
} // namespace YR::Display
