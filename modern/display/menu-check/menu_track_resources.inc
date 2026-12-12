// SPDX-License-Identifier: GPL-3.0-or-later
// Optional off-screen comparison with the game's resource and drawing code.
#include "bitfont.h"
#include "cd.h"
#include "dsurface.h"
#include "ini.h"
#include "mixfile.h"
#include "ownrdraw.h"
#include "pk.h"
#include "ramfile.h"
#include "srfcache.h"

#include <string>

extern const char Keys[];
extern bool GameInFocus;
void __fastcall FUN_00623880(Surface*, Rect*, wchar_t*, int, BitFont*, unsigned, int*, int, int, int, int);
void ODInitMasks();
int ODColorToHiColor(COLORREF color);
void __fastcall ODFillRectTrans(Rect*, Surface*, unsigned short, int);
void __fastcall ODDrawBevelDarken(const Rect&, Surface&, int, int);
namespace OwnerDraw {
extern int DefaultBorderColor;
int __fastcall PrintTextFixedLength(unsigned, BitFont*, const Rect&, const wchar_t*, int, int, int, Surface*, int);
extern int BevelLightColor, BevelShadowColor, PrimaryTextColor, DisabledTextColor, DisabledOverlayAlpha;
void DrawBeveledBorder(Surface&, const Rect&, int, int);
int __fastcall DrawWideText(Surface*, const wchar_t*, LTRBStruct*, BitFont*, unsigned, int, int, int, int, int);
}

#include "game/menu_controls.h"

namespace {
struct TrackColors : DSurface {
    static void Init()
    {
        RedRight = 11;
        RedLeft = 3;
        GreenRight = 5;
        GreenLeft = 2;
        BlueRight = 0;
        BlueLeft = 3;
        PrimaryColorMode = COLORMODE_565;
        ODInitMasks();
        OwnerDraw::Initialize();
    }
};

void TestOriginalTracks(ID3D11Device& device, ID3D11DeviceContext& context, Dx11FrameRenderer& frame,
    HWND settings, HWND volume, const std::string& dir)
{
    CD::Override_Swap(true);
    RAMFileClass keys(const_cast<char*>(Keys), static_cast<int>(std::strlen(Keys)));
    INIClass ini;
    ini.Load(keys);
    const auto key = ini.Get_PKey(true);
    MixFileClass langmd((dir + "/LANGMD.MIX").c_str(), &key), language((dir + "/LANGUAGE.MIX").c_str(), &key);
    MixFileClass md((dir + "/RA2MD.MIX").c_str(), &key), ra2((dir + "/RA2.MIX").c_str(), &key);
    MixFileClass cachemd("CACHEMD.MIX", &key), cache("CACHE.MIX", &key);
    MixFileClass localmd("LOCALMD.MIX", &key), local("LOCAL.MIX", &key);
    TrackColors::Init();
    BitText text;
    BitText::Instance = &text;
    auto* font = BitFont::Instance;
    Check(font && font->InternalPTR, "GAME.FNT");
    const auto& f = *font->InternalPTR;
    std::printf("GAME.FNT stride %d, height %d, line %d\n", f.Stride, f.FontHeight, font->field_1C);
    auto image = [](const char* name) {
        Check(SurfaceCache.CachePCX(name), name);
        auto* pcx = SurfaceCache.GetSurface(name);
        Check(pcx && pcx->Bytes_Per_Pixel() == 2, name);
        std::printf("%s %d x %d\n", name, pcx->Get_Width(), pcx->Get_Height());
        return pcx;
    };
    auto* grip = image("trakgrip.pcx");
    auto* left = image("trofl.pcx");
    auto* center = image("trofm.pcx");
    auto* right = image("trofr.pcx");
    auto borrow = [](Surface* s) -> MenuTrackImage {
        return {{s->Get_Width(), s->Get_Height()}, s->Lock(), unsigned(s->Stride())};
    };
    Dx11MenuLayer layer;
    const auto source = borrow(grip);
    Check(layer.Upload_Grip(context, settings, source.size, source.pixels, source.pitch), "original grip");
    grip->Unlock();
    Check(layer.Upload_Number_Art(context, settings, {borrow(left), borrow(center), borrow(right),
        f.SymbolTable, reinterpret_cast<const std::uint8_t*>(f.Bitmaps), f.Count, f.SymbolDataSize,
        f.Stride, f.FontHeight}), "original number field");
    right->Unlock();
    center->Unlock();
    left->Unlock();

    constexpr SIZE logical{320, 64};
    constexpr RECT clear[2]{};
    constexpr int x = 21, y = 15;
    constexpr unsigned mask = MenuTrackDrawn | (1u << unsigned(MenuItem::Music));
    std::unique_ptr<DSurface> reference(DSurface::Create_Memory_Surface(logical.cx, logical.cy));
    std::vector<std::uint16_t> base(logical.cx * logical.cy, BaseColor);
    Check(reference && SUCCEEDED(frame.Upload(device, context, {base.data(), logical.cx, logical.cy,
        logical.cx * sizeof(std::uint16_t)})), "original frame");
    const unsigned light = OwnerDraw::BevelLightColor, shadow = OwnerDraw::BevelShadowColor;
    const unsigned mid = (light & shadow) + (((light ^ shadow) & 0xfefefe) >> 1);
    for (SIZE size : {SIZE{128, 22}, SIZE{263, 21}}) {
        const int w = size.cx, h = size.cy;
        // Switch OD_TRACKNUMBERS at both ends without replacing the control.
        for (int value = -1; value <= 11; ++value) {
            const bool numbered = value >= 0 && value <= 10;
            const TrackBarLayout layout(w, numbered);
            const int offset = 1 + layout.ThumbOffset(numbered ? value : (value < 0 ? 0 : 6), numbered ? 10 : 6);
            const int disabled = value % 2 ? OwnerDraw::DisabledOverlayAlpha : -1;
            const unsigned color = disabled >= 0 ? OwnerDraw::DisabledTextColor : OwnerDraw::PrimaryTextColor;
            const MenuTrack track{size, offset, 64, unsigned(ODColorToHiColor(light)), unsigned(ODColorToHiColor(shadow)),
                unsigned(ODColorToHiColor(mid)), 12, numbered ? value : -1,
                unsigned(ODColorToHiColor(color)), font->field_1C, font->State_2C};
            Check(layer.Set_Track(context, settings, volume, MenuItem::Music, {x, y}, track, disabled,
                value == -1 ? base.data() : nullptr, logical.cx * 2), "original track");

            // Use the same surface operations as the fallback in TrackBarHandler.
            Check(reference->Fill(BaseColor), "reset reference");
            Rect client(x, y, w, h);
            ODFillRectTrans(&client, reference.get(), 0, 64);
            if (numbered) {
                Check(SurfaceCache.Draw(Rect(x + w - 49, y - 1, 50, center->Get_Height()), *reference, *center),
                    "reference tiles");
                auto blit = [&](int dst, Surface* piece) {
                    Check(reference->Blit_From(Rect(dst, y - 1, piece->Get_Width(), piece->Get_Height()),
                        *piece, piece->Get_Rect()), "reference caps");
                };
                blit(x + w - 49, left);
                blit(x + w + 1 - right->Get_Width(), right);
            }
            Rect thumb(x + offset, y, 12, h);
            Check(reference->Blit_From(thumb, *grip, grip->Get_Rect()), "reference grip");
            if (disabled >= 0) ODFillRectTrans(&thumb, reference.get(), 0, disabled);
            OwnerDraw::DrawBeveledBorder(*reference, Rect(x, y, w - layout.numberWidth, h), 2, 0);
            const int field = numbered ? 48 : -1;
            OwnerDraw::DrawBeveledBorder(*reference, Rect(x + w - field, y, field, h), 2, 0);
            if (numbered) {
                wchar_t number[8];
                swprintf_s(number, L"%d", value);
                LTRBStruct clip{x + w - 49, y, x + w, y + h};
                OwnerDraw::DrawWideText(reference.get(), number, &clip, font, color, 5, 12, 0, 0, 0);
            }
            const auto* pixels = static_cast<const std::uint16_t*>(reference->Lock());
            Check(pixels != nullptr, "lock CPU reference");
            const int stride = reference->Stride() / 2;
            ComparePixels(device, context, frame, layer, logical, value % 2 ? SIZE{533, 127} : logical,
                settings, clear, mask, [&](POINT p) { return pixels[p.y * stride + p.x]; });
            reference->Unlock();
        }
    }
    // Compare captured runs with the actual Win32 owner-draw text layout.
    // No window or IME context is acquired by this fixture.
    layer.Remove(settings);
    const bool previousFocus = GameInFocus;
    GameInFocus = true;
    constexpr RECT covered[2]{{21, 6, 32, 21}, {135, 7, 153, 32}};
    MenuPaint paint;
    auto comparePaint = [&](auto draw, bool scaled) {
        paint.Reset();
        Check(reference->Fill(BaseColor), "reset before capture");
        {
            MenuCapture capture(paint, reference.get());
            draw();
        }
        Check(layer.Set_Paint(context, settings, volume, paint), "upload menu paint");
        auto* clean = static_cast<const std::uint16_t*>(reference->Lock());
        Check(clean != nullptr, "capture check");
        for (int row = 0; row < logical.cy; ++row)
            for (int col = 0; col < logical.cx; ++col)
                Check(clean[row * reference->Stride() / 2 + col] == BaseColor, "capture skipped CPU draw");
        reference->Unlock();
        draw();
        const auto* pixels = static_cast<const std::uint16_t*>(reference->Lock());
        const int stride = reference->Stride() / 2;
        ComparePixels(device, context, frame, layer, logical, scaled ? SIZE{549, 121} : logical,
            settings, scaled ? covered : clear, paint.quads.empty() ? 0 : MenuPaintDrawn,
            [&](POINT p) { return pixels[p.y * stride + p.x]; });
        reference->Unlock();
    };
    for (int reveal : {0, 1, 3, 7, 15}) {
        for (int style : {16, 17, 18}) {
            comparePaint([&] {
                LTRBStruct clip{9, 6, 222, 36};
                OwnerDraw::DrawWideText(reference.get(), L"Menu \u4e2d\u6587\tA\r\nHello!", &clip, font,
                    OwnerDraw::PrimaryTextColor, style, 12, 0, reveal, 3);
            }, (style + reveal) % 2 != 0);
        }
    }
    for (int password : {0, 1}) {
        for (int focused : {0, 1}) {
            comparePaint([&] {
                wchar_t value[] = L"Player \u4e2d\u6587 name";
                int scroll = 0;
                Rect area(9, 6, 98, 18);
                FUN_00623880(reference.get(), &area, value, 9, font, OwnerDraw::PrimaryTextColor,
                    &scroll, focused, password, 0, 0);
            }, focused != 0);
        }
    }
    for (const char* name : {"cce_i.pcx", "cue_i.pcx", "cce_il.pcx", "cce_ir.pcx"}) {
        auto* box = image(name);
        for (int alpha : {-1, OwnerDraw::DisabledOverlayAlpha}) {
            comparePaint([&] {
                Rect rect(9, 6, 18, 18);
                if (MenuCapture::current) Menu_Image(paint, Menu_Rect(rect), box, false, {}, {}, alpha);
                else {
                    Check(reference->Blit_From(rect, *box, box->Get_Rect()), "checkbox");
                    if (alpha >= 0) ODFillRectTrans(&rect, reference.get(), 0, alpha);
                }
                LTRBStruct clip{35, 6, 232, 24};
                OwnerDraw::DrawWideText(reference.get(), L"Enable \u4e2d\u6587", &clip, font,
                    alpha < 0 ? OwnerDraw::PrimaryTextColor : OwnerDraw::DisabledTextColor, 4, 12, 0, 0, 0);
            }, alpha >= 0);
        }
    }
    for (int h : {24, 30}) {
        for (bool down : {false, true}) {
            auto piece = [&](const char* label) {
                char name[32];
                sprintf_s(name, "b%ce_%si%d.pcx", down ? 'd' : 'u', label, h);
                return image(name);
            };
            auto* l = piece("l");
            auto* m = piece("m");
            auto* r = piece("r");
            for (bool radio : {false, true}) for (bool disabled : {false, true}) {
                if (down && disabled) continue;
                const int width = radio ? 213 : 99;
                std::unique_ptr<DSurface> bg(DSurface::Create_Memory_Surface(width + 1, h + 5));
                Check(bg && bg->Fill(0x5b8f), "button background");
                comparePaint([&] {
                    Rect area(11, 6, width, h + 4);
                    const int top = area.Y + 2 + (down ? 2 : 0);
                    if (MenuCapture::current) {
                        Menu_Button(paint, Menu_Rect(area), bg.get(), nullptr, L"Test \u4e2d\u6587", font,
                            reference.get(), down, disabled, radio);
                        return;
                    }
                    Check(reference->Blit_From(Rect(11, 6, width + 1, h + 5), *bg, bg->Get_Rect()), "button bg");
                    Check(reference->Blit_From(Rect(11, top, 7, h), *l, Rect(0, 0, 7, h)), "button left");
                    Check(SurfaceCache.Draw(Rect(18, top, width - 10, m->Get_Height()), *reference, *m),
                        "button middle");
                    const int rh = r->Get_Height();
                    Check(reference->Blit_From(Rect(width + 1, top, 10, rh), *r, Rect(0, 0, 10, rh)), "button right");
                    LTRBStruct clip{11 + (down ? 2 : 0), top + (down ? 5 : 1), 9 + width,
                        top + l->Get_Height() - (radio ? 2 : 0)};
                    OwnerDraw::DrawWideText(reference.get(), L"Test \u4e2d\u6587", &clip, font,
                        OwnerDraw::PrimaryTextColor, 5, 12, 0, 0, 0);
                    if (disabled) ODFillRectTrans(&area, reference.get(), 0, 128);
                }, radio != down);
            }
        }
    }
    comparePaint([&] {
        if (MenuCapture::current) Menu_Bevel(paint, {8, 3, 219, 51});
        else OwnerDraw::DrawBeveledBorder(*reference, Rect(10, 5, 207, 44), 2, -1);
    }, true);
    std::puts("PASS original checkbox, button, radio and bevel software comparison");
    auto* icon = image("cue_i.pcx");
    std::unique_ptr<DSurface> parent(DSurface::Create_Memory_Surface(257, 64));
    Check(parent && parent->Fill(0xca93), "list background");
    for (int selection : {0, 1}) {
        comparePaint([&] {
            Rect rowArea(12, 5, 187, 42);
            Rect selected(12, 5 + 21 * selection, 187, 21);
            Rect iconArea(169, 6, 18, 18);
            if (MenuCapture::current) {
                Menu_Image(paint, Menu_Rect(rowArea), parent.get(), false, {187, 42}, {33, 7}, 87);
                Menu_Bevel(paint, {10, 3, 201, 49});
                paint.Fill(Menu_Rect(selected), 0x12bf);
                Menu_Image(paint, Menu_Rect(iconArea), icon, false, {}, {}, -1, 0, 0xf81f);
            } else {
                Check(reference->Blit_From(rowArea, *parent, Rect(33, 7, 187, 42)), "list parent");
                ODFillRectTrans(&rowArea, reference.get(), 0, 87);
                OwnerDraw::DrawBeveledBorder(*reference, rowArea, 2, -1);
                Check(reference->Fill_Rect(selected, 0x12bf), "list highlight");
                Check(SurfaceCache.DrawTrans(iconArea, *reference, *icon, short(0xf81f)), "list icon");
            }
            for (int row : {0, 1}) {
                OwnerDraw::PrintTextFixedLength(OwnerDraw::PrimaryTextColor, font, Rect(15, 5 + 21 * row, 65, 21),
                    row == selection ? L"First" : L"Other", 5, 0, 0, reference.get(), 0);
                OwnerDraw::PrintTextFixedLength(OwnerDraw::DisabledTextColor, font, Rect(89, 5 + 21 * row, 67, 21),
                    L"\u4e2d\u6587", 2, 0, 0, reference.get(), 0);
            }
        }, selection != 0);
    }
    const HWND drop = reinterpret_cast<HWND>(79);
    paint.Reset();
    paint.Fill({0, 0, 320, 64}, 0x48f7);
    Check(layer.Set_Paint(context, settings, drop, paint, MenuPlane::Drop), "dropdown upload");
    ComparePixels(device, context, frame, layer, logical, {523, 147}, settings, covered, MenuPaintDrawn,
        [](POINT) { return 0x48f7; }, MenuPlane::Drop);
    Check(layer.Remove(drop), "close dropdown");
    std::puts("PASS multi-column rows, selections, icons, dropdown and tooltip occlusion");
    const HWND tip = reinterpret_cast<HWND>(78);
    constexpr RECT tooltipCover[2]{{10, 12, 65, 36}, {125, 5, 182, 27}};
    paint.Reset();
    const Rect bounds(6, 3, 214, 51);
    Check(reference->Fill(BaseColor), "tooltip base");
    {
        MenuCapture capture(paint, reference.get());
        Menu_Tooltip(paint, bounds, 0xe75b, L"Tooltip \u4e2d\u6587", reference.get());
    }
    Check(layer.Set_Paint(context, settings, tip, paint, MenuPlane::Tooltip), "tooltip upload");
    Check(reference->Fill_Rect(bounds, 0xe75b), "tooltip fill");
    ODDrawBevelDarken(bounds, *reference, 8, 4);
    OwnerDraw::PrintTextFixedLength(OwnerDraw::PrimaryTextColor, nullptr, bounds, L"Tooltip \u4e2d\u6587",
        10, 1, 1, reference.get(), 0);
    OwnerDraw::DrawBeveledBorder(*reference, Rect(7, 4, 212, 49), 1, -1);
    const auto* tipPixels = static_cast<const std::uint16_t*>(reference->Lock());
    ComparePixels(device, context, frame, layer, logical, {481, 113}, settings, tooltipCover, MenuPaintDrawn,
        [&](POINT p) { return tipPixels[p.y * reference->Stride() / 2 + p.x]; }, MenuPlane::Tooltip);
    reference->Unlock();
    Check(layer.Remove(tip) && layer.Has_Items(), "hide tooltip and retain controls");
    std::puts("PASS tooltip bevel, Chinese caption and popup order");
    GameInFocus = previousFocus;
    Check(layer.Remove(volume) && !layer.Has_Items(), "remove menu paint");
    std::printf("PASS text and edit software comparison, GAME.FNT Chinese indices %u %u\n",
        f.SymbolTable[0x4e2d], f.SymbolTable[0x6587]);
    BitText::Instance = nullptr;
    std::puts("PASS original settings resources and software renderer, 26 track states");
}
} // namespace
