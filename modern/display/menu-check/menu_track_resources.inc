// SPDX-License-Identifier: GPL-3.0-or-later
// Optional off-screen comparison with the game's resource and drawing code.
#include "bitfont.h"
#include "ccfile.h"
#include "draw.h"
#include "game/menu_shapes.h"
#include "game/menu_transition.h"
#include "game/menu_blit.h"
#include "game/gpu_page_art.h"
#include "display/dx11_page_panels.h"
#include "_surface.h"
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
extern int VideoModeWidth, VideoModeHeight, DAT_00B0FA20;
extern bool DAT_00B0FBE0;
extern SHPStruct *DAT_00B0FAF8, *DAT_00B0FA74, *DAT_00B0FA38, *DAT_00B0FAE8, *DAT_00B0FA54;
extern SHPStruct *DAT_00B0FB50, *DAT_00B0FA04;
extern SHPStruct *DAT_00B0FB34, *DAT_00B0F9DC, *DAT_00B0FB00, *DAT_00B0FB30;
void __fastcall FUN_0072E920(Surface*, const Rect*);
extern Rect *DAT_00B0FC14, *DAT_00B0FC18;
extern SHPStruct* DAT_00B0FAC0;
void __fastcall FUN_0072D300(int);
void FUN_0072D350();
ConvertClass* FUN_0072D450();
void __fastcall FUN_0072E8C0(Surface*, const Rect*);
void __fastcall FUN_0072E860(Surface*, const Rect*);
extern SHPStruct* DAT_00B0FB1C;
void __fastcall FUN_0072D730(int);
void FUN_0072D780();
ConvertClass* FUN_0072D820();
void __fastcall FUN_0072EAD0(Surface*, const Rect*);
extern Rect *DAT_00B0FC20, *DAT_00B0FC24, *DAT_00B0FC10, *DAT_00B0FC28, *DAT_00B0FC2C, *DAT_00B0FC1C;
void Load_Interface_Shapes();
void Load_Interface_Palettes();
void __fastcall Layout_Interface_Art(int, int);
void Free_Interface_Rects();
void FUN_0072EF60();
void FUN_0072F140();
ConvertClass* FUN_0072E280();
ConvertClass* FUN_0072E2A0();
void __fastcall FUN_0072E450(Surface*, const Rect*, bool);
void __fastcall FUN_0072E730(Surface*, const Rect*, ConvertClass*, SHPStruct*, SHPStruct*);
extern bool GameInFocus;
extern int DAT_00AC48C8;
void __fastcall FUN_00623880(Surface*, Rect*, wchar_t*, int, BitFont*, unsigned, int*, int, int, int, int);
void ODInitMasks();
int ODColorToHiColor(COLORREF color);
void __fastcall ODFillRectTrans(Rect*, Surface*, unsigned short, int);
void __fastcall ODDrawBevelDarken(const Rect&, Surface&, int, int);
void ODDrawEdgeGlows(Surface&, const Rect&, BOOL, int, int, int, int, int);
void ODDrawArrowBitmap(Surface*, const Rect&, BOOL, BOOL, bool);
namespace OwnerDraw {
extern SHPStruct* SmallButtonAnimShape;
ConvertClass* GetSmallButtonAnimConvert();
extern int DefaultBorderColor;
extern int ScrollButtonBevelAlpha;
void __fastcall BlendGradientRect(const Rect&, Surface&, int, int);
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

void TestMenuTransitions(ID3D11Device& device, ID3D11DeviceContext& context, Dx11FrameRenderer& frame,
    SIZE size, HWND dialog, HWND control)
{
    Dx11MenuLayer layer;
    const auto item = reinterpret_cast<HWND>(702);
    const int count = DAT_00B0FA20;
    Check(count >= 4 && count <= MenuTransition::MaxRows, "transition row count");
    const Rect row = *DAT_00B0FC10, main = *DAT_00B0FC1C;
    const Rect window(0, 0, size.cx, size.cy);
    auto* shell = FUN_0072E280();
    auto* button = OwnerDraw::GetSmallButtonAnimConvert();
    auto* campaign = FUN_0072D450();
    std::unique_ptr<DSurface> expected(DSurface::Create_Memory_Surface(size.cx, size.cy));
    struct Probe : DSurface {
        using DSurface::DSurface;
        mutable unsigned locks{};
        bool fail{};
        void* Lock(Point2D at = Point2D(0, 0)) const override
        {
            ++locks;
            return fail ? nullptr : DSurface::Lock(at);
        }
    };
    auto alternate = std::make_unique<Probe>(size.cx, size.cy);
    std::unique_ptr<DSurface> visible(DSurface::Create_Memory_Surface(size.cx, size.cy));
    Check(expected && alternate && visible, "transition surfaces");
    const auto upload = [&](FrameDamage damage) {
        UINT transferred{};
        const auto* pixels = visible->Lock();
        Check(pixels && SUCCEEDED(frame.Upload(device, context, {pixels, unsigned(size.cx), unsigned(size.cy),
            unsigned(visible->Stride())}, damage, &transferred)) && visible->Unlock(), "transition base");
        return transferred;
    };
    const RECT caption{row.X - 8, row.Y + 7, row.X + 18, row.Y + 17};
    MenuPaint label;
    label.Fill(caption, 0xABCD);
    const RECT clear[2]{};
    const RECT popup[2]{{row.X, row.Y + 1, row.X + 41, row.Y + 22}, {7, 8, 59, 47}};
    unsigned original = 0, handoff = 0, shown = 0, peak = 0, prior = 0, maskBytes = 0;
    for (bool reverse : {false, true}) {
        // Title only, co-op with an overlapping exit, shifted last row
        // without exit, campaign, plain settings and an exit-only rail.
        for (int mode = 0; mode < 6; ++mode) {
            const bool rail = mode == 1 || mode == 2 || mode == 5;
            const bool title = mode < 3, screen = mode == 3, exitButton = mode == 1 || mode == 5 || screen;
            const int active = mode == 0 ? 1 : mode >= 4 ? 0 : 3;
            const int exitY = DAT_00B0FC28->Y - row.Height;
            const Rect strip = title ? Rect(DAT_00B0FC18->X, DAT_00B0FC18->Y, DAT_00B0FC18->Width,
                row.Y + row.Height * count) : Rect(row.X, row.Y, row.Width, row.Height * count);
            const MenuTransition::Layout layout{
                {OwnerDraw::SmallButtonAnimShape, button}, {DAT_00B0F9DC, shell},
                {DAT_00B0FAF8, shell}, {DAT_00B0FAC0, shell}, {DAT_00B0FB00, campaign}, {DAT_00B0FB34, campaign},
                row, *DAT_00B0FC14, *DAT_00B0FC20, *DAT_00B0FC18, main, exitY, size.cx >= 800 ? 80 : 0,
                rail, title, screen};
            int order[MenuTransition::MaxRows + 3]{};
            for (int i = 0; i < count; ++i) order[i] = i + 1;
            const int last = exitButton ? count : active;
            const int first = !reverse ? 0 : active ? 2 : exitButton ? count + 1 : 0;
            const int end = !reverse && last ? last + 5 : count + 9;
            order[count + 1] = !reverse && last ? last - 1 : count + 3;
            MenuTransition slide;
            slide.Build(layout, strip, count, active, exitButton, reverse, order, end);
            Check(!slide.paint.failed, "build indexed transition");
            peak = (std::max)(peak, unsigned(slide.paint.bytes.size()));
            Check(visible->Fill(BaseColor) && alternate->Fill(0x5761) && expected->Fill(0x5761),
                "different outgoing and incoming dialogs");
            // Reuse the outgoing texture, including the gap between regions.
            PendingFrameDamage pending;
            Check(upload(pending.Take()) == unsigned(size.cx * size.cy), "outgoing transition base");
            const auto copy = [&] {
                const auto damage = Copy_Menu_Frame(*visible, *alternate, true, strip, strip,
                    screen ? &main : nullptr, screen ? &main : nullptr);
                pending.Merge(damage);
                const auto transfer = pending.Take();
                const auto panel = screen ? FrameDamage::Region(Menu_Rect(main)) : FrameDamage{};
                Check(transfer.edges == FrameDamage::Region(Menu_Rect(strip)).edges && transfer.second == panel.edges,
                    "transition strip and optional panel published together");
                return upload(transfer) == unsigned(strip.Width * strip.Height + (screen ? main.Width * main.Height : 0));
            };
            const auto reference = [&](int step) {
                const auto draw = [&](SHPStruct* image, ConvertClass* colors, int index, Point2D at) {
                    Draw_Shape(*expected, *colors, reinterpret_cast<const ShapeSet*>(image), index, at, window, SHAPE_WIN_REL);
                    ++original;
                };
                if (rail && !reverse && step >= 6) draw(DAT_00B0F9DC, shell, 6, DAT_00B0FC14->Top_Left());
                if (title) {
                    const int phase = step - order[count + 1];
                    if (phase < 0 || phase >= 6) {
                        draw(DAT_00B0FAF8, shell, phase < 0 ? !reverse : reverse, DAT_00B0FC18->Top_Left());
                    } else {
                        draw(DAT_00B0FAF8, shell, 1, DAT_00B0FC20->Top_Left());
                        draw(DAT_00B0FAC0, shell, reverse ? 5 - phase : phase, DAT_00B0FC18->Top_Left());
                    }
                }
                if (rail && (step < 6 || reverse)) {
                    draw(DAT_00B0F9DC, shell, step >= 6 ? 0 : reverse ? 6 - step : step + 1, DAT_00B0FC14->Top_Left());
                }
                for (int i = 0; i < count; ++i) {
                    const bool quit = exitButton && i == count - 1;
                    const bool empty = i >= active && !quit;
                    const int phase = step - i - 1;
                    const int start = empty ? 0 : 1;
                    const int index = phase < 0 ? (reverse ? 10 : start) : phase >= 6 ? (reverse ? start : 10)
                        : (empty ? (reverse ? 16 : 11) : (reverse ? 10 : 5)) + phase * (reverse ? -1 : 1);
                    draw(OwnerDraw::SmallButtonAnimShape, button, index,
                        {row.X, quit ? exitY : row.Y + (i + int(rail)) * row.Height});
                }
                if (screen) {
                    auto at = main.Top_Left();
                    if (size.cx >= 800 && (step < 6 || reverse)) at.X += 80;
                    draw(step >= 6 && !reverse ? DAT_00B0FB34 : DAT_00B0FB00, campaign,
                        step >= 6 ? 0 : reverse ? 5 - step : step, at);
                }
            };
            Check(layer.Set_Paint(context, dialog, control, label), "crossing caption before transition");
            const auto submit = [&](const MenuPaint& list) {
                return layer.Set_Paint(context, dialog, item, list, MenuPlane::Transition);
            };
            if (screen) {
                auto missing = layout;
                missing.screen.shape = nullptr;
                MenuTransition bad;
                bad.Build(missing, strip, count, active, exitButton, reverse, order, end);
                Check(bad.paint.failed && !submit(bad.Step(first, true)) && layer.Has_Items(),
                    "missing transition retains existing controls");
                int attempted = 0;
                const int next = slide.Play(first, end, submit, [] { return true; }, [&](int) {
                    if (++attempted == 2) layer = {};
                });
                Check(next == first + 2 && !layer.Has_Items() && !submit(slide.Step(next, false)),
                    "lost slide stops before the next presentation");
                Check(!slide.Finish(*alternate, dialog, item, submit) && !MenuHandoff::current,
                    "interrupted playback cannot be sealed");
                Check(layer.Set_Paint(context, dialog, control, label), "restore caption after loss");
                Check(slide.Play(first, end, submit, [] { return false; }, [](int) {
                    Check(false, "present without seed");
                }) == first && layer.Remove(item), "failed seed does not advance playback");
                MenuTransition lost;
                lost.Build(layout, strip, count, active, exitButton, reverse, order, end);
                Check(lost.Play(first, end, submit, [] { return true; }, [&](int step) {
                    if (step == end - 1) layer = {};
                }) == end && !lost.Finish(*alternate, dialog, item, submit) && !MenuHandoff::current,
                    "device reset during final presentation rejects the handoff");
                Check(layer.Set_Paint(context, dialog, control, label), "restore controls after final reset");
                MenuPaint invalid;
                invalid.transitionCount = unsigned(slide.paint.quads.size()) + 1;
                Check(submit(slide.Step(first, true)) && !submit(invalid) && layer.Remove(item),
                    "reject out-of-range prefix");
            }
            int step = 0, uploads = 0;
            const auto next = slide.Play(first, end, [&](const MenuPaint& list) {
                if (!list.bytes.empty()) ++uploads;
                return submit(list);
            }, copy, [&](int current) {
                while (step <= current) reference(step++);
                Check(!layer.Has_Backdrop(dialog), "strip is not a full backdrop");
                const auto* ref = static_cast<const std::uint16_t*>(expected->Lock());
                const auto* seed = static_cast<const std::uint16_t*>(visible->Lock());
                const int pitch = expected->Stride() / 2, pitchBase = visible->Stride() / 2;
                const auto& cover = current % 3 == 1 ? popup : clear;
                const bool stripOnly = reverse && mode == 4;
                MenuStripOnly scope(stripOnly ? dialog : nullptr);
                ComparePixels(device, context, frame, layer, size, current % 2 ? SIZE{971, 683} : size,
                    dialog, cover, MenuPaintDrawn, [&](POINT p) -> std::uint16_t {
                        if (Contains(cover[0], p) || Contains(cover[1], p)) return seed[p.y * pitchBase + p.x];
                        if (!stripOnly && Contains(caption, p)) return 0xABCD;
                        if (Contains(Menu_Rect(strip), p) || (screen && Contains(Menu_Rect(main), p)))
                            return ref[p.y * pitch + p.x];
                        return BaseColor;
                    }, MenuPlane::Tooltip);
                expected->Unlock();
                visible->Unlock();
                ++shown;
            });
            Check(next == end && step == end && uploads == 1, "one upload for the complete slide");
            Check(!MenuStripOnly::current, "restore settings visibility");
            alternate->locks = 0;
            Check(slide.Finish(*alternate, dialog, item, submit) && MenuHandoff::current
                && !layer.Has_Backdrop(dialog) && !submit(slide.Step(first, false)), "seal slide only");
            handoff += alternate->locks;
            auto* held = MenuHandoff::current;
            prior += unsigned(held->source.quads.size()) - held->first;
            maskBytes = (std::max)(maskBytes, unsigned(held->released.size() * 4));
            Check(!held->Matches(alternate.get(), size.cx + 1, size.cy)
                && !held->Matches(visible.get(), size.cx, size.cy), "resolution or surface change");
            Check(!held->Publish(visible.get(), Menu_Rect(window)) && !held->published, "wrong surface");
            const auto* ref = static_cast<const std::uint16_t*>(expected->Lock());
            const int pitch = expected->Stride() / 2;
            const auto at = [&](POINT p) { return ref[p.y * pitch + p.x]; };
            // Retire and re-add controls without losing the final step. The
            // shifted row must not appear until the surrounding page arrives.
            Check(layer.Remove(control) && layer.Has_Items(), "keep final step after child removal");
            ComparePixels(device, context, frame, layer, size, size, dialog, clear, MenuPaintDrawn,
                [&](POINT p) { return Contains(Menu_Rect(strip), p) || (screen && Contains(Menu_Rect(main), p))
                    ? at(p) : BaseColor; });
            const auto checkCache = [&](Rect source, auto pixel) {
                DSurface cache(source.Width, source.Height);
                Check(cache.Blit_From(cache.Get_Rect(), *visible, source, false, true)
                    && MenuTransition::Read(*alternate, Menu_Rect(source), &cache), "read visible background");
                const auto* result = static_cast<const std::uint16_t*>(cache.Lock());
                Check(result, "borrow visible background cache");
                for (int y = 0; y < source.Height; ++y)
                    for (int x = 0; x < source.Width; ++x)
                        Check(result[y * cache.Stride() / 2 + x] == pixel(POINT{x + source.X, y + source.Y}),
                            "cache contains visible final pixels");
                cache.Unlock();
            };
            checkCache({row.X - 5, row.Y, row.Width + 5, row.Height * 2}, [&](POINT p) {
                return Contains(Menu_Rect(strip), p) ? at(p) : BaseColor;
            });
            Check(layer.Set_Paint(context, dialog, control, label), "new caption over retained slide");
            upload(Copy_Menu_Frame(*visible, *alternate, true, window, window));
            Check(held->Publish(alternate.get(), Menu_Rect(window)), "publish surrounding page");
            ComparePixels(device, context, frame, layer, size, {971, 683}, dialog, clear, MenuPaintDrawn,
                [&](POINT p) { return Contains(caption, p) ? std::uint16_t(0xABCD) : at(p); });
            Check(layer.Remove(control), "remove new caption");
            // Exercise a genuine subsequent read and a second overlapping
            // access after an edit. No pixel outside the requested area may
            // have been touched, even in the independent campaign panel.
            const Rect patch = screen ? Rect(main.X + 108, main.Y + 35, 69, 39)
                : Rect(row.X + 14, row.Y + (rail ? row.Height : 0) + 2, 72, 31);
            const RECT area = Menu_Rect(patch);
            alternate->locks = 0;
            Check(MenuTransition::Read(*alternate, {-10,-10,0,0}) && !alternate->locks, "outside read");
            alternate->fail = true;
            Check(!MenuTransition::Read(*alternate, area) && IsRectEmpty(&held->changed), "failed read is retryable");
            alternate->fail = false;
            Check(MenuTransition::Read(*alternate, area), "resolve requested pixels");
            const auto* alt = static_cast<const std::uint16_t*>(alternate->Lock());
            Check(alt, "borrow recovered patch");
            for (int y = 0; y < size.cy; ++y) {
                for (int x = 0; x < size.cx; ++x) {
                    const POINT p{x,y};
                    Check(alt[y * alternate->Stride() / 2 + x] == (Contains(area, p) ? at(p) : 0x5761),
                        "read only the requested patch");
                }
            }
            alternate->Unlock();
            Check(alternate->Fill_Rect(patch, 0x139E), "software patch edit");
            alternate->locks = 0;
            Check(MenuTransition::Read(*alternate, area) && !alternate->locks, "same patch needs no second borrow");
            ComparePixels(device, context, frame, layer, size, size, dialog, clear, MenuPaintDrawn, at);
            checkCache(patch, at);
            const Rect left(patch.X, patch.Y, 11, patch.Height);
            const Rect right(patch.X + 11, patch.Y, patch.Width - 11, patch.Height);
            upload(Copy_Menu_Frame(*visible, *alternate, true, left, left));
            Check(held->Publish(alternate.get(), Menu_Rect(left)), "publish first part of edit");
            ComparePixels(device, context, frame, layer, size, size, dialog, clear, MenuPaintDrawn,
                [&](POINT p) { return Contains(Menu_Rect(left), p) ? std::uint16_t(0x139E) : at(p); });
            upload(Copy_Menu_Frame(*visible, *alternate, true, right, right));
            Check(held->Publish(alternate.get(), Menu_Rect(right)), "publish rest of edit");
            const auto edited = [&](POINT p) { return Contains(area, p) ? std::uint16_t(0x139E) : at(p); };
            ComparePixels(device, context, frame, layer, size, size, dialog, clear, MenuPaintDrawn, edited);
            checkCache(patch, edited);
            // Only the fixture asks for all remaining pixels. This exposes
            // hidden lead-in frames, transparency and any extra shifted row.
            Check(MenuTransition::Read(*alternate, Menu_Rect(window)), "read remaining pixels");
            alt = static_cast<const std::uint16_t*>(alternate->Lock());
            Check(alt, "borrow complete recovery");
            for (int y = 0; y < size.cy; ++y)
                for (int x = 0; x < size.cx; ++x)
                    Check(alt[y * alternate->Stride() / 2 + x] == edited({x,y}), "alternate after deferred recovery");
            alternate->Unlock();
            upload(Copy_Menu_Frame(*visible, *alternate, true, window, window));
            if (mode == 0) {
                MenuPaint page;
                page.Fill(Menu_Rect(window), 0x7259);
                Check(layer.Set_Paint(context, dialog, dialog, page, MenuPlane::Backdrop)
                    && !MenuHandoff::current && !layer.Remove(item), "page retires only the transition");
                ComparePixels(device, context, frame, layer, size, size, dialog, clear, MenuBackdropDrawn,
                    [](POINT) { return 0x7259; });
                Check(layer.Remove(dialog), "clear replacement page");
            } else if (mode == 1) {
                layer = {};
            } else if (mode == 2) {
                Check(layer.Set_Paint(context, control, dialog, label) && layer.Remove(control), "switch dialog");
            } else Check(layer.Remove(item), "retire handoff");
            Check(!MenuHandoff::current && !layer.Has_Items(), "release decoded sources and mask");
            ComparePixels(device, context, frame, layer, size, size, dialog, clear, 0, edited);
            expected->Unlock();
        }
    }
    Check(!handoff && prior && prior < original, "no software access at handoff");
    Check(visible->Fill(BaseColor), "restore base");
    upload(FrameDamage::Full());
    std::printf("PASS partial transition seed, GPU handoff, clipped reads, reset and replacement %ldx%ld\n",
        size.cx, size.cy);
    std::printf("PASS independent slides %ldx%ld, %u frames, reference draws %u, prior final draws %u, "
        "handoff CPU locks %u, peak indexed bytes %u, mask bytes %u\n",
        size.cx, size.cy, shown, original, prior, handoff, peak, maskBytes);
}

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
    MixFileClass ntrlmd("NTRLMD.MIX", &key), neutral("NEUTRAL.MIX", &key);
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

    constexpr SIZE logical{320, 96};
    constexpr RECT clear[2]{};
    constexpr int x = 21, y = 15;
    constexpr unsigned mask = MenuTrackDrawn | (1u << unsigned(MenuItem::Music));
    std::unique_ptr<DSurface> reference(DSurface::Create_Memory_Surface(logical.cx, logical.cy));
    std::vector<std::uint16_t> base(logical.cx * logical.cy, BaseColor);
    Check(reference && SUCCEEDED(frame.Upload(device, context, {base.data(), logical.cx, logical.cy,
        logical.cx * sizeof(std::uint16_t)})), "original frame");
    const unsigned light = OwnerDraw::BevelLightColor, shadow = OwnerDraw::BevelShadowColor;
    const unsigned mid = (light & shadow) + (((light ^ shadow) & 0xfefefe) >> 1);
    const auto savedColors = AresUI::DialogColors;
    const AresUI::ControlColors defaults;
    INIClass custom;
    custom.Put_String("UISettings", "Color.Text", "12,34,56");
    custom.Put_String("UISettings", "Color.Disabled", "102,103,104");
    auto& colors = AresUI::DialogColors;
    colors.Read(custom);
    Check(Menu_Checkbox_Color(false) == RGB(12,34,56) && Menu_Checkbox_Color(true) == RGB(102,103,104)
        && Menu_Slider_Color(false) == RGB(12,34,56) && Menu_Slider_Color(true) == RGB(102,103,104)
        && Menu_Button_Color(false, true) == RGB(12,34,56) && Menu_Button_Color(true, true) == RGB(12,34,56),
        "inherit UISettings colors and preserve missing Button.Disabled");
    custom.Put_String("UISettings", "Color.Slider.Text", "40,224,136");
    custom.Put_String("UISettings", "Color.Slider.Disabled", "240,104,32");
    custom.Put_String("UISettings", "Color.Checkbox.Text", "12,160,240");
    custom.Put_String("UISettings", "Color.Checkbox.Disabled", "184,92,240");
    custom.Put_String("UISettings", "Color.Button.Text", "56,208,88");
    custom.Put_String("UISettings", "Color.Button.Disabled", "0,0,0");
    custom.Put_String("UISettings", "Color.Radio.Text", "248,80,24");
    AresUI::ControlColors overrides;
    overrides.Read(custom);
    Check(overrides.Button == RGB(56,208,88) && overrides.ButtonDisabled == 0
        && overrides.Radio == RGB(248,80,24) && overrides.Slider == RGB(40,224,136)
        && overrides.SliderDisabled == RGB(240,104,32) && overrides.Checkbox == RGB(12,160,240)
        && overrides.CheckboxDisabled == RGB(184,92,240), "distinct custom UISettings colors");
    // Exercise both palettes on the existing size and state matrix.
    for (SIZE size : {SIZE{128, 22}, SIZE{263, 21}}) {
        colors = size.cx == 128 ? defaults : overrides;
        const int w = size.cx, h = size.cy;
        // Switch OD_TRACKNUMBERS at both ends without replacing the control.
        for (int value = -1; value <= 11; ++value) {
            const bool numbered = value >= 0 && value <= 10;
            const TrackBarLayout layout(w, numbered);
            const int offset = 1 + layout.ThumbOffset(numbered ? value : (value < 0 ? 0 : 6), numbered ? 10 : 6);
            const int disabled = value % 2 ? OwnerDraw::DisabledOverlayAlpha : -1;
            const unsigned color = disabled >= 0 ? colors.SliderDisabled : colors.Slider;
            const MenuTrack track{size, offset, 64, unsigned(ODColorToHiColor(light)), unsigned(ODColorToHiColor(shadow)),
                unsigned(ODColorToHiColor(mid)), 12, numbered ? value : -1,
                unsigned(ODColorToHiColor(Menu_Slider_Color(disabled >= 0))), font->field_1C, font->State_2C};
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
    for (int cursor : {0, 1, 2}) for (bool blink : {false, true}) {
        comparePaint([&] {
            wchar_t text[] = L"Player name";
            Rect area(9, 6, blink ? 62 : 185, 20);
            int scroll = 0;
            DAT_00AC48C8 = blink;
            Draw_Menu_Edit_Run(reference.get(), &area, text, 6, font, OwnerDraw::PrimaryTextColor,
                &scroll, 1, 0, 0, 0, {L"\u4e2d\u6587", 2, cursor, 1});
        }, blink);
    }
    std::puts("PASS IME composition snapshot, cursor positions, clipping and blink");
    for (const char* name : {"cce_i.pcx", "cue_i.pcx", "cce_il.pcx", "cce_ir.pcx"}) {
        auto* box = image(name);
        colors = std::strcmp(name, "cce_i.pcx") == 0 ? defaults : overrides;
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
                    MenuCapture::current ? Menu_Checkbox_Color(alpha >= 0)
                        : (alpha < 0 ? colors.Checkbox : colors.CheckboxDisabled), 4, 12, 0, 0, 0);
            }, alpha >= 0);
        }
    }
    for (int h : {24, 30}) {
        colors = h == 24 ? defaults : overrides;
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
                    const int ink = radio ? colors.Radio :
                        (disabled && colors.ButtonDisabled >= 0 ? colors.ButtonDisabled : colors.Button);
                    OwnerDraw::DrawWideText(reference.get(), L"Test \u4e2d\u6587", &clip, font, ink, 5, 12, 0, 0, 0);
                    if (disabled) ODFillRectTrans(&area, reference.get(), 0, 128);
                }, radio != down);
            }
        }
    }
    comparePaint([&] {
        if (MenuCapture::current) Menu_Bevel(paint, {8, 3, 219, 51});
        else OwnerDraw::DrawBeveledBorder(*reference, Rect(10, 5, 207, 44), 2, -1);
    }, true);
    colors = savedColors;
    std::puts("PASS original checkbox, button, radio and bevel software comparison");
    std::puts("PASS default, inherited and custom checkbox, slider, radio and button colors");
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
    for (auto* name : {"sbgript.pcx", "sbgripm.pcx", "sbgripb.pcx", "gsbgript.pcx", "gsbgripm.pcx",
             "gsbgripb.pcx", "dnarrowp.pcx", "uparrowp.pcx", "dnarrowr.pcx", "uparrowr.pcx",
             "gdnarrowp.pcx", "guparrowp.pcx", "gdnarrowr.pcx", "guparrowr.pcx"}) image(name);
    std::unique_ptr<DSurface> panel(DSurface::Create_Memory_Surface(187, 94));
    Check(panel && panel->Fill(0x8764), "scroll parent");
    for (bool dark : {false, true}) for (bool pressed : {false, true}) {
        comparePaint([&] {
            const int top = pressed ? 22 : 41;
            const int bottom = top + 19;
            if (MenuCapture::current) {
                Menu_Scroll(paint, {38, 4, 56, 92}, panel.get(), {11, 3}, nullptr, 71,
                    top, bottom, dark, pressed, !pressed);
                return;
            }
            Rect area(38, 4, 18, 88);
            Check(reference->Blit_From(area, *panel, Rect(11, 3, 18, 88)), "scroll background");
            OwnerDraw::DrawBeveledBorder(*reference, area, 2, -1);
            auto* mid = SurfaceCache.GetSurface(dark ? "gsbgripm.pcx" : "sbgripm.pcx");
            auto* a = SurfaceCache.GetSurface(dark ? "gsbgript.pcx" : "sbgript.pcx");
            auto* b = SurfaceCache.GetSurface(dark ? "gsbgripb.pcx" : "sbgripb.pcx");
            SurfaceCache.Draw(Rect(38, 4 + top, mid->Get_Width(), 19), *reference, *mid);
            Rect source(0, 0, mid->Get_Height(), mid->Get_Width());
            reference->Blit_From(Rect(38, 4 + top, 18, a->Get_Height()), *a, source);
            reference->Blit_From(Rect(38, 4 + bottom - b->Get_Height(), 18, a->Get_Height()), *b, source);
            for (bool up : {false, true}) {
                Rect button(38, up ? 4 : 70, 18, 22);
                const bool down = up ? pressed : !pressed;
                reference->Blit_From(button, *panel, Rect(11, button.Y - 1, 18, 22));
                ODFillRectTrans(&button, reference.get(), 0xffff, 71);
                ODDrawEdgeGlows(*reference, button, !down, 2, 127, 127, 127, 127);
                ODDrawArrowBitmap(reference.get(), button, up, down, dark);
            }
        }, dark);
        comparePaint([&] {
            Rect area(8, 5, 154, 24);
            if (MenuCapture::current) {
                Menu_Image(paint, Menu_Rect(area), panel.get(), false, {154, 24}, {0, 0}, 65);
                paint.quads.back().mode = 7;
                paint.quads.back().key = dark ? 3 : 2;
                Menu_Bevel(paint, {6, 3, 164, 31});
                Menu_Arrow(paint, {143, 6}, pressed, pressed, dark, dark ? 65 : -1);
            } else {
                reference->Blit_From(area, *panel, Rect(0, 0, 154, 24));
                ODFillRectTrans(&area, reference.get(), 0, 65);
                ODFillRectTrans(&area, reference.get(), 0, 65);
                OwnerDraw::DrawBeveledBorder(*reference, area, 2, -1);
                ODDrawArrowBitmap(reference.get(), Rect(143, 6, 154, 24), pressed, pressed, dark);
                if (dark) ODFillRectTrans(&area, reference.get(), 0, 65);
            }
        }, pressed);
    }
    std::puts("PASS scroll grip, end caps, arrows and combo dimming");
    for (int ms : {0, 299, 300, 499, 500, 1000}) {
        comparePaint([&] {
            Rect bar(53, 6, 32, 12);
            Rect row(9, 4, 187, 20);
            const int amount = (ms << 16) / 1000;
            const unsigned color = ms < 300 ? 0x600 : ms < 500 ? 0xc600 : 0xc000;
            const int selected = ms % 2 ? 0x16ae : -1;
            if (MenuCapture::current) {
                Menu_Image(paint, Menu_Rect(row), parent.get(), false, {187, 20}, {3, 1}, 63);
                if (selected >= 0) paint.Fill(Menu_Rect(row), selected);
                paint.Ping({bar.X, bar.Y}, amount, color, selected);
            } else {
                reference->Blit_From(row, *parent, Rect(3, 1, 187, 20));
                ODFillRectTrans(&row, reference.get(), 0, 63);
                if (selected >= 0) reference->Fill_Rect(row, selected);
                OwnerDraw::BlendGradientRect(bar, *reference, color, amount);
            }
        }, ms % 2 != 0);
    }
    std::puts("PASS ping gradients over highlighted and dimmed rows");
    const HWND drop = reinterpret_cast<HWND>(79);
    paint.Reset();
    paint.Fill({0, 0, logical.cx, logical.cy}, 0x48f7);
    Check(layer.Set_Paint(context, settings, drop, paint, MenuPlane::Drop), "dropdown upload");
    ComparePixels(device, context, frame, layer, logical, {523, 147}, settings, covered, MenuPaintDrawn,
        [](POINT) { return 0x48f7; }, MenuPlane::Drop);
    Check(layer.Remove(drop), "close dropdown");
    std::puts("PASS multi-column rows, selections, icons, dropdown and tooltip occlusion");
    auto palette = [](const char* name) {
        CCFileClass file(name);
        unsigned char data[768];
        Check(file.Is_Available(), name);
        Check(file.Read(data, sizeof data) == sizeof data, "read palette");
        PaletteClass result;
        for (int i = 0; i < 256; ++i)
            result[i] = RGBClass(data[i*3] << 2, data[i*3+1] << 2, data[i*3+2] << 2);
        return result;
    };
    const auto buttonColors = palette("SDBTNANM.PAL");
    ConvertClass buttonDrawer(buttonColors, buttonColors, *reference);
    SHPReference button("SDBTNANM.SHP");
    Check(button.Get_Count() == 17, "SDBTNANM.SHP frame count");
    for (int i = 0; i < button.Get_Count(); ++i) {
        comparePaint([&] {
            const Point2D at(i % 2 ? -10 : 8, 5);
            Rect clip = reference->Get_Rect();
            if (MenuCapture::current) Menu_Shape(paint, &button, &buttonDrawer, i, at, Menu_Rect(clip));
            else Draw_Shape(*reference, buttonDrawer, reinterpret_cast<const ShapeSet*>(&button), i, at, clip, SHAPE_WIN_REL);
            if (i >= 2 && i <= 4) {
                LTRBStruct caption{at.X, 6, at.X + button.Get_Width() - 2, 5 + button.Get_Height()};
                OwnerDraw::DrawWideText(reference.get(), L"Menu \u4e2d\u6587", &caption, font,
                    OwnerDraw::PrimaryTextColor, 5, 12, 0, 0, 0);
            }
        }, i % 2 != 0);
    }
    std::printf("PASS SDBTNANM.SHP %dx%d, %d frames against Draw_Shape\n",
        button.Get_Width(), button.Get_Height(), button.Get_Count());
    for (bool reverse : {true, false}) {
        for (bool exitButton : {true, false}) {
            MenuSlide slide;
            const int order[] = {1, 2};
            const Rect row(8, 5, button.Get_Width(), button.Get_Height());
            Check(reference->Fill(BaseColor), "initial button strip");
            for (int step = 0; step < 9; ++step) {
                slide.Step(&button, &buttonDrawer, row, 2, 1, exitButton, row.Y + row.Height, reverse, step, order);
                for (int i = 0; i < 2; ++i) {
                    const bool empty = i && !exitButton;
                    const int phase = step - order[i];
                    const int start = empty ? 0 : 1;
                    const int frameId = phase < 0 ? (reverse ? 10 : start) : phase >= 6 ? (reverse ? start : 10)
                        : (empty ? (reverse ? 16 : 11) : (reverse ? 10 : 5)) + phase * (reverse ? -1 : 1);
                    Draw_Shape(*reference, buttonDrawer, reinterpret_cast<const ShapeSet*>(&button), frameId,
                        Point2D(row.X, row.Y + i * row.Height), reference->Get_Rect(), SHAPE_WIN_REL);
                }
                if (reverse && step < 2) continue;
                Check(layer.Set_Paint(context, settings, volume, slide.paint), "menu slide");
                const auto* pixels = static_cast<const std::uint16_t*>(reference->Lock());
                const int stride = reference->Stride() / 2;
                ComparePixels(device, context, frame, layer, logical, step % 2 ? SIZE{517, 197} : logical,
                    settings, clear, MenuPaintDrawn, [&](POINT p) { return pixels[p.y * stride + p.x]; });
                reference->Unlock();
            }
        }
    }
    std::puts("PASS opening and closing transitions including hidden steps, empty rows and exit buttons");
    // Restore the control under the tooltip for the next comparison.
    paint.Reset();
    paint.Fill({12, 9, 35, 25}, 0xfff0);
    Check(layer.Set_Paint(context, settings, volume, paint), "control beneath tooltip");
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
    // Load the same neutral MIX art as Load_Interface_Art without creating
    // another set of archives. Call the original layout and both CPU passes.
    const auto oldWidth = VideoModeWidth, oldHeight = VideoModeHeight;
    auto* oldSurface = AlternateSurface;
    AlternateSurface = reference.get();
    Load_Interface_Shapes();
    Load_Interface_Palettes();
    DAT_00B0FBE0 = true;
    for (SIZE size : {SIZE{640, 480}, SIZE{800, 600}, SIZE{1024, 768}}) {
        VideoModeWidth = size.cx;
        VideoModeHeight = size.cy;
        Layout_Interface_Art(size.cx, size.cy);
        std::unique_ptr<DSurface> screen(DSurface::Create_Memory_Surface(size.cx, size.cy));
        const Rect area(0, 0, size.cx, size.cy);
        const bool compact = size.cx == 640;
        base.assign(size.cx * size.cy, BaseColor);
        Check(screen && SUCCEEDED(frame.Upload(device, context, {base.data(), unsigned(size.cx), unsigned(size.cy),
            unsigned(size.cx * 2)})), "menu base upload");
        for (bool empty : {false, true}) {
            const MenuBackdrop art{FUN_0072E280(), FUN_0072E2A0(), OwnerDraw::GetSmallButtonAnimConvert(),
                FUN_0072E280(), DAT_00B0FAF8, DAT_00B0FA74, OwnerDraw::SmallButtonAnimShape, DAT_00B0FA38,
                compact ? DAT_00B0FAE8 : DAT_00B0FA54, compact ? DAT_00B0FB50 : DAT_00B0FA04,
                *DAT_00B0FC20, *DAT_00B0FC24, *DAT_00B0FC10, *DAT_00B0FC28, *DAT_00B0FC2C, *DAT_00B0FC1C,
                DAT_00B0FA20, empty};
            paint.Reset();
            art.Build(paint, size);
            Check(layer.Set_Paint(context, settings, settings, paint, MenuPlane::Backdrop), "menu backdrop");
            Check(screen->Fill(0), "clear background");
            FUN_0072E450(screen.get(), &area, !empty);
            FUN_0072E730(screen.get(), &area, FUN_0072E280(), DAT_00B0FB50, DAT_00B0FA04);
            const auto* pixels = static_cast<const std::uint16_t*>(screen->Lock());
            const int stride = screen->Stride() / 2;
            ComparePixels(device, context, frame, layer, size, empty ? SIZE{1333, 735} : size, settings,
                empty ? covered : clear, MenuBackdropDrawn, [&](POINT p) { return pixels[p.y * stride + p.x]; });
            screen->Unlock();
        }
        Check(layer.Remove(settings) && !layer.Has_Backdrop(settings), "release main backdrop");
        FUN_0072D730(0);
        Check(DAT_00B0FB1C && FUN_0072D820(), "score image and palette");
        const MenuBackdrop score{FUN_0072E280(), FUN_0072E2A0(), OwnerDraw::GetSmallButtonAnimConvert(),
            FUN_0072D820(), DAT_00B0FAF8, DAT_00B0FA74, OwnerDraw::SmallButtonAnimShape, DAT_00B0FA38,
            compact ? DAT_00B0FAE8 : DAT_00B0FA54, DAT_00B0FB1C,
            *DAT_00B0FC20, *DAT_00B0FC24, *DAT_00B0FC10, *DAT_00B0FC28, *DAT_00B0FC2C, *DAT_00B0FC1C,
            DAT_00B0FA20, true};
        Rect dim(DAT_00B0FC1C->X + 25, DAT_00B0FC1C->Y + 70, compact ? 365 : 480, 241);
        paint.Reset();
        score.Build(paint, size, Menu_Rect(dim));
        Check(layer.Set_Paint(context, settings, settings, paint, MenuPlane::Backdrop), "score backdrop");
        Check(screen->Fill(0), "clear score reference");
        FUN_0072EAD0(screen.get(), &area);
        ODFillRectTrans(&dim, screen.get(), 0, 0x9f);
        FUN_0072D780();
        const auto* pixels = static_cast<const std::uint16_t*>(screen->Lock());
        const int stride = screen->Stride() / 2;
        ComparePixels(device, context, frame, layer, size, {1251, 793}, settings, clear, MenuBackdropDrawn,
            [&](POINT p) { return pixels[p.y * stride + p.x]; });
        screen->Unlock();
        Check(layer.Remove(settings) && !layer.Has_Backdrop(settings), "release score backdrop");
        std::printf("PASS multiplayer score artwork and dimming at %ld x %ld\n", size.cx, size.cy);
        FUN_0072D300(0);
        Check(DAT_00B0FB34 && DAT_00B0FC14 && DAT_00B0F9DC && FUN_0072D450(), "co-op art");
        MenuBackdrop coop = score;
        coop.screen = FUN_0072D450();
        coop.main = DAT_00B0FB34;
        coop.emptyRows = false;
        paint.Reset();
        coop.Build_Coop(paint, size, DAT_00B0F9DC, DAT_00B0FC14->Top_Left());
        Check(layer.Set_Paint(context, settings, settings, paint, MenuPlane::Backdrop), "co-op backdrop");
        Check(screen->Fill(0), "clear co-op reference");
        FUN_0072E450(screen.get(), &area, true);
        FUN_0072E730(screen.get(), &area, coop.screen, DAT_00B0FB34, DAT_00B0FB34);
        FUN_0072E8C0(screen.get(), &area);
        FUN_0072E860(screen.get(), &area);
        const auto* lobby = static_cast<const std::uint16_t*>(screen->Lock());
        ComparePixels(device, context, frame, layer, size, {1281, 777}, settings, covered, MenuBackdropDrawn,
            [&](POINT p) { return lobby[p.y * stride + p.x]; });
        screen->Unlock();
        Check(layer.Remove(settings) && !layer.Has_Backdrop(settings), "release co-op backdrop");
        Check(DAT_00B0FB00 && DAT_00B0FB30 && DAT_00B0FB30->Get_Count() > 29, "campaign art");
        paint.Reset();
        coop.Build_Campaign(paint, size, DAT_00B0FB00);
        Check(layer.Set_Paint(context, settings, settings, paint, MenuPlane::Backdrop), "campaign backdrop");
        Dx11PagePanels animation;
        constexpr SIZE client{1197, 797};
        const HWND child = reinterpret_cast<HWND>(0x72b);
        const Rect box((compact ? 24 : 104) + (size.cx > 800 ? (size.cx - 800) / 2 : 0),
            142 + (size.cy > 600 ? (size.cy - 600) / 2 : 0), 424, 220);
        auto compareFrame = [&](int step) {
            Check(screen->Fill(0), "clear campaign reference");
            FUN_0072E450(screen.get(), &area, true);
            FUN_0072E730(screen.get(), &area, coop.screen, DAT_00B0FB34, DAT_00B0FB34);
            FUN_0072E920(screen.get(), &area);
            if (step >= 0) {
                auto* panel = animation.Begin(settings, child, PanelSlot::ScoreAnimation, Menu_Rect(box), nullptr);
                Check(panel && Page_Shape(*panel, *coop.screen, DAT_00B0FB30, box.Top_Left(), box, step)
                    && animation.Commit(device, context), "campaign animation upload");
                Draw_Shape(*screen, *coop.screen, reinterpret_cast<ShapeSet*>(DAT_00B0FB30),
                    step, box.Top_Left(), area, SHAPE_WIN_REL);
            }
            const auto* ref = static_cast<const std::uint16_t*>(screen->Lock());
            ComparePixels(device, context, frame, layer, size, client, settings, clear, MenuBackdropDrawn,
                [&](POINT p) { return ref[p.y * stride + p.x]; }, MenuPlane::Control, [&] {
                    const auto mask = step < 0 ? 0ull : 1ull << unsigned(PanelSlot::ScoreAnimation);
                    Check(animation.Draw(context, settings, client, size, clear) == mask, "campaign animation layer");
                });
            screen->Unlock();
        };
        compareFrame(1);
        compareFrame(29); // Score_Dialog_Proc holds this frame on wraparound.
        Check(animation.Remove(child) && layer.Has_Backdrop(settings), "hide campaign animation");
        compareFrame(-1);
        Check(layer.Remove(settings) && !layer.Has_Backdrop(settings), "release campaign backdrop");
        std::printf("PASS campaign backdrop, moving and final animation frames and removal at %ld x %ld\n",
            size.cx, size.cy);
        TestMenuTransitions(device, context, frame, size, settings, volume);
        FUN_0072D350();
        std::printf("PASS co-op campaign backdrop and rails at %ld x %ld\n", size.cx, size.cy);
        // The software animation fallback copies only a strip and an optional
        // panel. Keep an unrelated GPU control live through both uploads.
        std::unique_ptr<DSurface> visible(DSurface::Create_Memory_Surface(size.cx, size.cy));
        Check(visible && visible->Fill(BaseColor), "menu transition surface");
        auto upload = [&](FrameDamage damage) {
            UINT pixels{};
            const auto* src = visible->Lock();
            Check(src && SUCCEEDED(frame.Upload(device, context, {src, unsigned(size.cx), unsigned(size.cy),
                unsigned(visible->Stride())}, damage, &pixels)), "menu transition upload");
            Check(visible->Unlock(), "menu transition release");
            return pixels;
        };
        upload(FrameDamage::Full());
        Rect strip = *DAT_00B0FC10;
        strip.Height *= DAT_00B0FA20;
        const Rect main = *DAT_00B0FC1C;
        const RECT control{strip.X - 10, strip.Y, strip.X + 10, strip.Y + 12};
        paint.Reset();
        paint.Fill(control, 0x1234);
        Check(layer.Set_Paint(context, settings, volume, paint), "control crossing menu strip");
        // This unreported marker must not reach the texture on a strip upload.
        Check(visible->Fill_Rect(Rect(0, 0, 1, 1), 0xffff), "outside transition marker");
        auto compareCopy = [&](bool withPanel) {
            const auto dirty = Copy_Menu_Frame(*visible, *screen, true, strip, strip,
                withPanel ? &main : nullptr, withPanel ? &main : nullptr);
            const auto panel = withPanel ? FrameDamage::Region(Menu_Rect(main)) : FrameDamage{};
            Check(dirty.edges == FrameDamage::Region(Menu_Rect(strip)).edges && dirty.second == panel.edges
                && !visible->Is_Locked() && !screen->Is_Locked(),
                "transition damage and lock balance");
            PendingFrameDamage pending;
            pending.Take();
            pending.Merge(dirty);
            const auto pixels = upload(pending.Take());
            Check(pixels == unsigned(strip.Width * strip.Height + (withPanel ? main.Width * main.Height : 0)),
                "only the two clipped menu rectangles were transferred");
            const auto* ref = static_cast<const std::uint16_t*>(screen->Lock());
            constexpr RECT exposed[2]{};
            ComparePixels(device, context, frame, layer, size, size, settings, exposed, MenuPaintDrawn,
                [&](POINT p) -> std::uint16_t {
                    if (Contains(control, p)) return 0x1234;
                    const bool copied = Contains(Menu_Rect(strip), p) || (withPanel && Contains(Menu_Rect(main), p));
                    return copied ? ref[p.y * stride + p.x] : BaseColor;
                });
            screen->Unlock();
            const auto edges = dirty.Area();
            std::printf("PASS menu %s at %ld x %ld, upload %u of %ld bounding pixels\n",
                withPanel ? "strip + panel" : "strip", size.cx, size.cy, pixels,
                (edges.right - edges.left) * (edges.bottom - edges.top));
        };
        compareCopy(false);
        Check(visible->Fill_Rect(Rect(0, 0, 1, 1), BaseColor), "restore marker");
        const Rect gap(strip.X, main.Y, 1, 1);
        Check(visible->Fill_Rect(gap, 0xffff), "marker between copied panels");
        compareCopy(true);
        Check(visible->Fill_Rect(gap, BaseColor), "restore panel gap");
        Check(layer.Remove(volume), "release transition control");
        const Rect dest(-3, 12, 27, 28), src(12, -5, 27, 28);
        const auto clipped = Copy_Menu_Frame(*visible, *screen, true, dest, src);
        Check(clipped.edges == FrameDamage::Region({0, 17, 24, 40}).edges, "both menu clips");
        upload(clipped);
        const auto* result = static_cast<const std::uint16_t*>(visible->Lock());
        ComparePixels(device, context, frame, layer, size, {871, 631}, settings, clear, 0,
            [&](POINT p) { return result[p.y * stride + p.x]; });
        visible->Unlock();
        // Owner draw may request another whole-dialog copy even when only
        // a control changed. Use the original campaign art as the reference.
        const auto fullCopy = [&] {
            const auto dirty = Copy_Menu_Frame(*visible, *screen, true, area, area);
            Check(!screen->Is_Locked() && !visible->Is_Locked(), "full copy lock balance");
            return upload(dirty);
        };
        const auto verify = [&](bool overlay) {
            const auto* ref = static_cast<const std::uint16_t*>(screen->Lock());
            Check(ref != nullptr, "lock full menu reference");
            constexpr RECT exposed[2]{};
            ComparePixels(device, context, frame, layer, size, size, settings, exposed, overlay ? MenuPaintDrawn : 0,
                [&](POINT p) { return overlay && Contains(control, p) ? 0x1234 : ref[p.y * stride + p.x]; });
            Check(screen->Unlock(), "release full menu reference");
        };
        fullCopy();
        verify(false);
        {
            WindowFrameDamage writes;
            bool shown = false;
            Check(writes.Take_For_Paint(shown, true).edges == UINT64_MAX, "initial window damage");
            const auto write = [&](int x, int y) {
                const Rect pixel(x, y, 1, 1);
                auto* data = static_cast<std::uint16_t*>(screen->Lock());
                Check(data != nullptr, "lock covered menu edit");
                data[y * stride + x] ^= 0x07e0;
                Check(screen->Unlock(), "unlock covered menu edit");
                writes.Merge(Copy_Menu_Frame(*visible, *screen, true, pixel, pixel));
            };
            write(3, 7);
            writes.Cover_With_Page();
            shown = true;
            Check(!writes.Take_For_Paint(shown, true).Has_Update() && shown, "page holds earlier edit");
            GamePage loading;
            loading.size = size;
            loading.background.Box(0, 0, size.cx, size.cy, 0x634d);
            Dx11Page page;
            Check(page.Begin(device, size) && page.Render(device, context, loading), "render loading cover");
            constexpr SIZE scaled{1147, 803};
            ComparePixels(device, context, frame, layer, size, scaled, settings, clear, 0,
                [](POINT) { return 0x634d; }, MenuPlane::Control, [&] {
                    ComPtr<ID3D11RenderTargetView> target;
                    context.OMGetRenderTargets(1, target.GetAddressOf(), nullptr);
                    Check(target && frame.Draw_Sprite_Scene(context, *target.Get(), scaled.cx, scaled.cy,
                        *page.View(), size.cx, size.cy), "draw loading cover");
                });
            // A second page can be superseded before WM_PAINT. Neither
            // the covered edit nor the intervening write may disappear.
            write(4, 7);
            writes.Cover_With_Page();
            write(size.cx - 1, size.cy - 1);
            const auto resumed = upload(writes.Take_For_Paint(shown, true));
            Check(!shown && resumed == 3, "coalesced writes around page");
            verify(false);
            writes.Cover_With_Page();
            shown = true;
            writes.Merge(FrameDamage::Unchanged_Copy());
            Check(!upload(writes.Take_For_Paint(shown, true)) && !shown, "unchanged copy retires page");
            write(9, 11);
            writes.Cover_With_Page();
            Check(upload(writes.Take_For_Paint(shown, true)) == 1, "explicit close before first paint");
            verify(false);
            const Rect untracked(37, 53, 1, 1);
            Check(visible->Fill_Rect(untracked, 0xf81f) && screen->Fill_Rect(untracked, 0xf81f),
                "unreported edit outside later copy");
            writes.Invalidate();
            writes.Cover_With_Page();
            shown = true;
            write(14, 17);
            const auto unknown = upload(writes.Take_For_Paint(shown, true));
            Check(!shown && unknown == unsigned(area.Size()), "covered unknown survives a local copy");
            verify(false);
            std::printf("PASS menu behind page %ld x %ld, coalesced %u, unchanged 0, close 1, unknown %u\n",
                size.cx, size.cy, resumed, unknown);
        }
        Check(!fullCopy(), "unchanged menu image uploaded");
        Check(layer.Set_Paint(context, settings, volume, paint), "cover menu change");
        auto* edit = static_cast<std::uint16_t*>(screen->Lock());
        Check(edit != nullptr, "lock menu edit");
        edit[strip.Y * stride + strip.X] ^= 1;
        Check(screen->Unlock() && fullCopy() == 1, "one changed menu pixel");
        verify(true);
        Check(layer.Remove(volume) && !fullCopy(), "reveal updated pixel without upload");
        verify(false);
        edit = static_cast<std::uint16_t*>(screen->Lock());
        Check(edit != nullptr, "lock menu corners");
        edit[0] ^= 0x8000;
        edit[size.cy * stride - 1] ^= 1;
        Check(screen->Unlock() && fullCopy() == 2, "two distant changes in a single menu copy");
        verify(false);
        Check(screen->Fill(0) && !fullCopy(), "blank menu clear");
        verify(false);
        Check(!fullCopy(), "unchanged blank menu uploaded");
        Check(screen->Fill_Rect(Rect(17, 9, 1, 1), 1) && fullCopy() == 1, "nonzero word after clear");
        verify(false);
        Check(screen->Fill(0) && fullCopy() == 1, "small erasure remains local");
        frame.Invalidate_Base();
        Check(fullCopy() == unsigned(area.Size()), "rebuild despite unchanged copy");
        verify(false);
        std::printf("PASS menu %ld x %ld, full-copy pixels repeated 0, covered 1, reveal 0, corners 2, "
            "blank clear and repeat 0, rebuild %d\n", size.cx, size.cy, area.Size());
        const Rect missing(size.cx, size.cy, 1, 1);
        Check(Copy_Menu_Frame(*visible, *screen, true, strip, strip, &missing, &missing).edges == UINT64_MAX
            && Copy_Menu_Frame(*visible, *screen, true, Rect(0, 0, 1, 1), Rect(0, 0, 2, 2)).edges == UINT64_MAX
            && Copy_Menu_Frame(*visible, *screen, false, strip, strip).edges == UINT64_MAX,
            "failed second copy, scaling and game dialogs retain full damage");
        Check(visible->Lock() && Copy_Menu_Frame(*visible, *screen, true, strip, strip).edges == UINT64_MAX
            && visible->Is_Locked() && visible->Unlock() && !visible->Is_Locked(), "outer writer owns damage");
        PendingFrameDamage pending;
        pending.Add(clipped.Area());
        Check(pending.Take().edges == UINT64_MAX, "pending full update survives a clipped copy");
        pending.Merge(FrameDamage::Unchanged_Copy());
        const auto same = pending.Take();
        Check(same.Has_Update() && !same.edges && !pending.Take().Has_Update(), "repeat retires page, not pixels");
        pending.Merge(clipped);
        pending.Merge(same);
        Check(pending.Take().edges == clipped.edges, "repeat preserves a pending local update");
        pending.Invalidate();
        pending.Merge(same);
        Check(pending.Take().edges == UINT64_MAX, "repeat preserves unknown damage");
        Free_Interface_Rects();
    }
    // Odd pitch in pixels, an unaligned second row and the last scalar word.
    const Rect odd(0, 0, 35, 7);
    std::unique_ptr<DSurface> a(DSurface::Create_Memory_Surface(35, 7)), b(DSurface::Create_Memory_Surface(35, 7));
    Check(a && b && a->Fill_Rect(Rect(15, 1, 20, 1), 0xabcd), "odd menu surface");
    const auto tail = Copy_Menu_Frame(*b, *a, true, odd, odd);
    Check(tail.edges == FrameDamage::Region({15, 1, 35, 2}).edges && !tail.second
        && !Copy_Menu_Frame(*b, *a, true, odd, odd).edges, "SIMD and scalar tail");
    Check(a->Fill_Rect(Rect(34, 6, 1, 1), 0xffff)
        && Copy_Menu_Frame(*b, *a, true, odd, odd).edges == FrameDamage::Region({34, 6, 35, 7}).edges,
        "final scalar pixel");
    Check(a->Fill(0) && a->Fill_Rect(Rect(33, 6, 1, 1), 1)
        && !Copy_Menu_Frame(*b, *a, true, odd, odd).Is_Black(), "nonzero scalar tail prevents clear");
    Check(b->Lock() && Copy_Menu_Frame(*b, *a, true, odd, odd).edges == UINT64_MAX && b->Unlock(),
        "nested full copy retains unknown damage");
    FUN_0072EF60();
    FUN_0072F140();
    DAT_00B0FBE0 = false;
    VideoModeWidth = oldWidth;
    VideoModeHeight = oldHeight;
    AlternateSurface = oldSurface;
    std::puts("PASS main menu backdrop, original 640, 800 and centered 1024 layouts");
    BitText::Instance = nullptr;
    std::puts("PASS original settings resources and software renderer, 26 track states");
}
} // namespace
