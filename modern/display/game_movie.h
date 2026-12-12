// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

struct BinkInfo;
class BinkHandle;
class MovieSubtitles;
struct VQHandle;
struct ID3D11Device;
struct ID3D11DeviceContext;
struct tagRECT;

namespace YR::Display {

// Calls are synchronous on the game window thread. The decoder owns the
// identity until Unregister, and the renderer never retains decoder planes.
void Register_Menu_Movie(BinkInfo* movie) noexcept;
bool Try_Upload_Menu_Movie(BinkInfo* movie, int x, int y);

// Only the blocking window player owns this layer. Both the decoder and
// its optional caption source outlive registration, even during recovery.
void Register_Fullscreen_Movie(BinkInfo* movie, BinkHandle* player = nullptr) noexcept;
bool Fullscreen_Frame_Active(BinkInfo* movie) noexcept;

class Dx11MovieLayer;
struct MovieCaption {
    const void* cue = nullptr;
    bool Update(Dx11MovieLayer&, ID3D11Device&, ID3D11DeviceContext&, MovieSubtitles*,
        int width, int height, int offsetX = 0, int offsetY = 0);
};
bool Update_Bink_Caption(MovieCaption&, Dx11MovieLayer&, ID3D11Device&, ID3D11DeviceContext&, BinkHandle&);
bool Try_Upload_Fullscreen_Movie(BinkInfo* movie, int x, int y);
void Discard_Fullscreen_Frame(BinkInfo* movie) noexcept;
void Unregister_Movie(BinkInfo* movie) noexcept;

struct VqaPlane;
void Register_Vqa_Movie(VQHandle* movie) noexcept;
void Unregister_Vqa_Movie(VQHandle* movie) noexcept;
bool Vqa_Frame_Active(VQHandle* movie) noexcept;
bool Try_Upload_Vqa_Movie(VQHandle* movie, const VqaPlane& frame,
    int x, int y, int width, int height, int canvasWidth, int canvasHeight,
    int sourceX, int sourceY, MovieSubtitles* subtitles);
bool Repaint_Vqa_Frame(VQHandle* movie);
void Forget_Vqa_Backdrop(VQHandle* movie) noexcept;

// Sidebar coordinates until the corresponding sidebar copy succeeds.
// Same vertical aperture as RadarClass::Play_Movie's sidebar patch.
inline constexpr int RadarMovieHeight = 110;
void Radar_Dialog_Cover(tagRECT& dialog, tagRECT& tooltip, tagRECT& dropdown) noexcept;
bool Try_Upload_Radar_Movie(BinkInfo* movie, int x, int y);
bool Try_Upload_Radar_Vqa(VQHandle* movie, const VqaPlane& plane, int x, int y);
bool Get_Radar_Vqa_Plane(VQHandle* movie, VqaPlane& plane);
bool Get_Radar_Bink_Pixels(BinkInfo* movie, VqaPlane& plane);
void Discard_Radar_Vqa(VQHandle* movie) noexcept;
void Begin_Radar_Movie(bool playing) noexcept;
void Cover_Radar_Movie(int x, int y, int width, int height) noexcept;
void Copy_Radar_Movie(int x, int y, int width, int height, int dx, int dy) noexcept;
void Clear_Radar_Movie() noexcept;

// Called outside the surface locks after device loss. Reuse the decoded
// image, including the player's RGB565 fallback, without advancing playback.
bool Repaint_Fullscreen_Frame(BinkInfo* movie, BinkHandle* player, int x, int y);

} // namespace YR::Display
