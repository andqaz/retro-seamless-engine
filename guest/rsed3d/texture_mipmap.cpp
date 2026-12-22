/**
 * Поддержка автоматических mip-уровней в клиенте Direct3D 9.
 * У приложения остаётся только базовая поверхность, остальные уровни
 * создаются HAL. После вытеснения восстанавливается выбранный фильтр.
 */
#include "texture_slots.hpp"

HRESULT ensureAutoMip(Texture *t) {
    if (t->uploaded || !(t->usage & D3DUSAGE_AUTOGENMIPMAP))
        return S_OK;
    const unsigned id = unsigned(t - slots);
    const auto &base = t->layout.level[0];
    HRESULT hr = command(RD_AUTOGEN_CREATE, id, base.width, base.height, t->format, t->usage);
    if (FAILED(hr)) return hr;
    if (t->autoFilter != D3DTEXF_LINEAR) {
        hr = command(RD_AUTOGEN_FILTER, id, t->autoFilter);
        if (FAILED(hr)) {
            command(RD_FREE, id);
            return hr;
        }
    }
    t->uploaded = true;
    return S_OK;
}

void initAutoMip() {
    textureTable.GetAutoGenFilterType = [](IDirect3DTexture9 *obj) {
        return texture(obj)->autoFilter;
    };
    textureTable.SetAutoGenFilterType = [](IDirect3DTexture9 *obj, D3DTEXTUREFILTERTYPE filter) {
        auto *t = texture(obj);
        if (!(t->usage & D3DUSAGE_AUTOGENMIPMAP) || (filter != D3DTEXF_POINT && filter != D3DTEXF_LINEAR))
            return D3DERR_INVALIDCALL;
        auto hr = ensureAutoMip(t);
        if (SUCCEEDED(hr))
            hr = command(RD_AUTOGEN_FILTER, unsigned(t - slots), filter);
        if (SUCCEEDED(hr)) t->autoFilter = filter;
        return hr;
    };
    textureTable.GenerateMipSubLevels = [](IDirect3DTexture9 *obj) {
        auto *t = texture(obj);
        if (!(t->usage & D3DUSAGE_AUTOGENMIPMAP) || t->locked) return;
        if (t->pending) textureTable.PreLoad(obj);
        if (!t->pending && t->uploaded)
            command(RD_AUTOGEN_GENERATE, unsigned(t - slots));
    };
}
