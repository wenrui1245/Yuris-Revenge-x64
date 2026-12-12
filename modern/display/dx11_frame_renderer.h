// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "dx11_presenter.h"

#include <d3d11.h>
#include <wrl/client.h>

namespace YR::Display {

class Dx11FrameRenderer {
public:
    HRESULT Initialize(ID3D11Device& device);
    HRESULT Upload(ID3D11Device& device, ID3D11DeviceContext& context, Rgb565FrameView frame,
        FrameDamage damage = FrameDamage::Full(), UINT* uploadedPixels = nullptr);
    void Invalidate_Base() noexcept { sourceAddress = 0; }
    bool Draw(ID3D11DeviceContext& context, ID3D11RenderTargetView& target, UINT width, UINT height) const;
    bool Draw_Sprite_Scene(ID3D11DeviceContext& context, ID3D11RenderTargetView& target,
        UINT clientWidth, UINT clientHeight, ID3D11ShaderResourceView& pixels,
        UINT sceneWidth, UINT sceneHeight) const;

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> spritePixelShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> spriteDimensions;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> frameTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> frameView;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> frameClear;
    UINT frameWidth = 0;
    UINT frameHeight = 0;
    std::uintptr_t sourceAddress = 0;
    std::size_t sourcePitch = 0;
};

} // namespace YR::Display
