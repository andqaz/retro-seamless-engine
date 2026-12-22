/**
 * Реализация блоков состояния в D3D9 HAL хоста. Слот связан с одним устройством.
 * Для стандартных наборов фиксируем поддерживаемые числовые состояния через
 * Begin/End, чтобы блок не удерживал удалённые ресурсы за пределами бюджета VM.
 */
#include "d3d.hpp"

void RseD3d::clearBlocks() {
    if (device_ && recording_) {
        Ref<IDirect3DStateBlock9> discarded;
        device_->EndStateBlock(&discarded);
    }
    recording_ = false;
    for (auto &b : blocks_)
        b.Reset();
}

namespace {
// Чтение текущих значений и запись тех же значений в блок не меняют активное состояние.
HRESULT snapshot(IDirect3DDevice9 *device, D3DSTATEBLOCKTYPE type, IDirect3DStateBlock9 **out) {
    const bool vertex = type != D3DSBT_PIXELSTATE;
    const bool pixel = type != D3DSBT_VERTEXSTATE;
    HRESULT hr = device->BeginStateBlock();
    if (FAILED(hr))
        return hr;
    auto render = [&](D3DRENDERSTATETYPE k) {
        DWORD value;
        if (SUCCEEDED(device->GetRenderState(k, &value)))
            device->SetRenderState(k, value);
    };
    if (pixel) {
        for (auto key : {D3DRS_ZENABLE,
                         D3DRS_FILLMODE,
                         D3DRS_SHADEMODE,
                         D3DRS_ZWRITEENABLE,
                         D3DRS_ALPHATESTENABLE,
                         D3DRS_LASTPIXEL,
                         D3DRS_SRCBLEND,
                         D3DRS_DESTBLEND,
                         D3DRS_ZFUNC,
                         D3DRS_ALPHAREF,
                         D3DRS_ALPHAFUNC,
                         D3DRS_DITHERENABLE,
                         D3DRS_ALPHABLENDENABLE,
                         D3DRS_FOGCOLOR,
                         D3DRS_FOGTABLEMODE,
                         D3DRS_FOGSTART,
                         D3DRS_FOGEND,
                         D3DRS_FOGDENSITY,
                         D3DRS_STENCILENABLE,
                         D3DRS_STENCILFAIL,
                         D3DRS_STENCILZFAIL,
                         D3DRS_STENCILPASS,
                         D3DRS_STENCILFUNC,
                         D3DRS_STENCILREF,
                         D3DRS_STENCILMASK,
                         D3DRS_STENCILWRITEMASK,
                         D3DRS_TEXTUREFACTOR,
                         D3DRS_COLORWRITEENABLE,
                         D3DRS_COLORWRITEENABLE1,
                         D3DRS_COLORWRITEENABLE2,
                         D3DRS_COLORWRITEENABLE3,
                         D3DRS_BLENDOP,
                         D3DRS_SCISSORTESTENABLE,
                         D3DRS_SLOPESCALEDEPTHBIAS,
                         D3DRS_DEPTHBIAS,
                         D3DRS_MULTISAMPLEANTIALIAS,
                         D3DRS_MULTISAMPLEMASK,
                         D3DRS_TWOSIDEDSTENCILMODE,
                         D3DRS_CCW_STENCILFAIL,
                         D3DRS_CCW_STENCILZFAIL,
                         D3DRS_CCW_STENCILPASS,
                         D3DRS_CCW_STENCILFUNC,
                         D3DRS_BLENDFACTOR,
                         D3DRS_SRGBWRITEENABLE,
                         D3DRS_SEPARATEALPHABLENDENABLE,
                         D3DRS_SRCBLENDALPHA,
                         D3DRS_DESTBLENDALPHA,
                         D3DRS_BLENDOPALPHA})
            render(key);
        for (unsigned i = 0; i < 8; ++i) {
            DWORD value;
            for (auto key :
                 {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1,
                  D3DTSS_ALPHAARG2, D3DTSS_BUMPENVMAT00, D3DTSS_BUMPENVMAT01, D3DTSS_BUMPENVMAT10,
                  D3DTSS_BUMPENVMAT11, D3DTSS_BUMPENVLSCALE, D3DTSS_BUMPENVLOFFSET, D3DTSS_COLORARG0,
                  D3DTSS_ALPHAARG0, D3DTSS_RESULTARG, D3DTSS_CONSTANT})
                if (SUCCEEDED(device->GetTextureStageState(i, key, &value)))
                    device->SetTextureStageState(i, key, value);
        }
    }
    for (unsigned i = 0; i < samplerCount; ++i) {
        if (i < pixelSamplers ? !pixel : !vertex) continue;
        const auto id = samplerId(i);
        for (unsigned j = D3DSAMP_ADDRESSU; j <= D3DSAMP_DMAPOFFSET; ++j) {
            DWORD value;
            auto key = D3DSAMPLERSTATETYPE(j);
            if (SUCCEEDED(device->GetSamplerState(id, key, &value)))
                device->SetSamplerState(id, key, value);
        }
    }
    if (vertex) {
        for (auto key : {D3DRS_CULLMODE,
                         D3DRS_LIGHTING,
                         D3DRS_AMBIENT,
                         D3DRS_SPECULARENABLE,
                         D3DRS_FOGENABLE,
                         D3DRS_FOGVERTEXMODE,
                         D3DRS_RANGEFOGENABLE,
                         D3DRS_COLORVERTEX,
                         D3DRS_LOCALVIEWER,
                         D3DRS_NORMALIZENORMALS,
                         D3DRS_DIFFUSEMATERIALSOURCE,
                         D3DRS_SPECULARMATERIALSOURCE,
                         D3DRS_AMBIENTMATERIALSOURCE,
                         D3DRS_EMISSIVEMATERIALSOURCE,
                         D3DRS_CLIPPING,
                         D3DRS_CLIPPLANEENABLE,
                         D3DRS_VERTEXBLEND,
                         D3DRS_POINTSIZE,
                         D3DRS_POINTSIZE_MIN,
                         D3DRS_POINTSIZE_MAX,
                         D3DRS_POINTSCALEENABLE,
                         D3DRS_POINTSCALE_A,
                         D3DRS_POINTSCALE_B,
                         D3DRS_POINTSCALE_C,
                         D3DRS_POINTSPRITEENABLE,
                         D3DRS_INDEXEDVERTEXBLENDENABLE})
            render(key);
        for (unsigned i = 0; i < 8; ++i)
            for (auto key : {D3DTSS_TEXCOORDINDEX, D3DTSS_TEXTURETRANSFORMFLAGS}) {
                DWORD value;
                if (SUCCEEDED(device->GetTextureStageState(i, key, &value)))
                    device->SetTextureStageState(i, key, value);
            }
        for (unsigned i = 0; i < maxLights; ++i) {
            D3DLIGHT9 light;
            BOOL enabled;
            if (SUCCEEDED(device->GetLight(i, &light)) && SUCCEEDED(device->GetLightEnable(i, &enabled))) {
                device->SetLight(i, &light);
                device->LightEnable(i, enabled);
            }
        }
    }
    if (type == D3DSBT_ALL) {
        D3DVIEWPORT9 viewport;
        if (SUCCEEDED(device->GetViewport(&viewport)))
            device->SetViewport(&viewport);
        D3DMATERIAL9 material;
        if (SUCCEEDED(device->GetMaterial(&material)))
            device->SetMaterial(&material);
        RECT rect;
        if (SUCCEEDED(device->GetScissorRect(&rect)))
            device->SetScissorRect(&rect);
        for (unsigned i = 0; i < maxClipPlanes; ++i) {
            float plane[4];
            if (SUCCEEDED(device->GetClipPlane(i, plane)))
                device->SetClipPlane(i, plane);
        }
        for (unsigned i = 0; i <= 511; ++i) {
            if (i != D3DTS_VIEW && i != D3DTS_PROJECTION && (i < D3DTS_TEXTURE0 || i > D3DTS_TEXTURE7) &&
                i < D3DTS_WORLD)
                continue;
            auto key = D3DTRANSFORMSTATETYPE(i);
            D3DMATRIX m;
            if (SUCCEEDED(device->GetTransform(key, &m)))
                device->SetTransform(key, &m);
        }
    }
    // Регистры констант не содержат ссылок на программы.
    float floats[256 * 4];
    int ints[16 * 4];
    BOOL bools[16];
    if (pixel) {
        if (SUCCEEDED(device->GetPixelShaderConstantF(0, floats, 224)))
            device->SetPixelShaderConstantF(0, floats, 224);
        if (SUCCEEDED(device->GetPixelShaderConstantI(0, ints, 16)))
            device->SetPixelShaderConstantI(0, ints, 16);
        if (SUCCEEDED(device->GetPixelShaderConstantB(0, bools, 16)))
            device->SetPixelShaderConstantB(0, bools, 16);
    }
    if (vertex) {
        if (SUCCEEDED(device->GetVertexShaderConstantF(0, floats, 256)))
            device->SetVertexShaderConstantF(0, floats, 256);
        if (SUCCEEDED(device->GetVertexShaderConstantI(0, ints, 16)))
            device->SetVertexShaderConstantI(0, ints, 16);
        if (SUCCEEDED(device->GetVertexShaderConstantB(0, bools, 16)))
            device->SetVertexShaderConstantB(0, bools, 16);
    }
    return device->EndStateBlock(out);
}
} // namespace

HRESULT RseD3d::block(std::span<const unsigned> words) {
    if (words.size() != 4 || words[2] >= blocks_.size())
        return D3DERR_INVALIDCALL;
    auto op = BlockOp(words[1]);
    auto &slot = blocks_[words[2]];
    if (op != BlockOp::Create && words[3])
        return D3DERR_INVALIDCALL;
    if (op == BlockOp::Begin) {
        if (recording_ || words[2])
            return D3DERR_INVALIDCALL;
        auto hr = device_->BeginStateBlock();
        recording_ = SUCCEEDED(hr);
        return hr;
    }
    if (!words[2])
        return D3DERR_INVALIDCALL;
    if (op == BlockOp::End) {
        if (!recording_ || slot)
            return D3DERR_INVALIDCALL;
        auto hr = device_->EndStateBlock(&slot);
        recording_ = false;
        return hr;
    }
    if (op == BlockOp::Create) {
        if (recording_ || slot || words[3] < D3DSBT_ALL || words[3] > D3DSBT_VERTEXSTATE)
            return D3DERR_INVALIDCALL;
        return snapshot(device_.Get(), D3DSTATEBLOCKTYPE(words[3]), &slot);
    }
    if (!slot)
        return D3DERR_INVALIDCALL;
    if (op == BlockOp::Free) {
        slot.Reset();
        return D3D_OK;
    }
    if (recording_)
        return D3DERR_INVALIDCALL;
    if (op == BlockOp::Capture)
        return slot->Capture();
    if (op == BlockOp::Apply)
        return slot->Apply();
    return D3DERR_INVALIDCALL;
}
