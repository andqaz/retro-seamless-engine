/**
 * Реализует захват и применение гостевой части блока D3D9.
 * Состояния HAL сохраняются в src/rse/d3d_blocks.cpp, синхронизацию
 * жизненного цикла обеих частей выполняет blocks.cpp.
 */
#include "block_bindings.hpp"

namespace rse_block {
Bindings *recording;

void Bindings::select(DWORD type) {
    hasVertex = hasFormat = type != D3DSBT_PIXELSTATE;
    hasPixel = type != D3DSBT_VERTEXSTATE;
    hasIndices = hasPalette = type == D3DSBT_ALL;
    rates = hasVertex ? (1u << _countof(streams)) - 1 : 0;
    sources = hasIndices ? rates : 0;
    stages = hasIndices ? (1u << _countof(textures)) - 1 : 0;
}

void Bindings::format(IDirect3DVertexDeclaration9 *value, DWORD code) {
    hasFormat = true;
    fvf = code;
    set(declaration, value);
}

namespace {
// Методы Get возвращают уже удерживаемую ссылку. При ошибке старая остаётся действительной.
template<class T, class Get> HRESULT replace(T *&slot, Get get) {
    T *next = nullptr;
    const auto hr = get(&next);
    if (SUCCEEDED(hr)) {
        if (slot) slot->lpVtbl->Release(slot);
        slot = next;
    }
    return hr;
}
}

HRESULT Bindings::capture(IDirect3DDevice9 *d) {
    auto &v = deviceTable;
    HRESULT hr = S_OK;
    if (hasFormat) {
        hr = v.GetFVF(d, &fvf);
        if (SUCCEEDED(hr))
            hr = replace(declaration, [&](auto out) { return v.GetVertexDeclaration(d, out); });
    }
    if (hasVertex && SUCCEEDED(hr))
        hr = replace(vertex, [&](auto out) { return v.GetVertexShader(d, out); });
    if (hasPixel && SUCCEEDED(hr))
        hr = replace(pixel, [&](auto out) { return v.GetPixelShader(d, out); });
    if (hasIndices && SUCCEEDED(hr))
        hr = replace(indices, [&](auto out) { return v.GetIndices(d, out); });
    if (hasPalette && SUCCEEDED(hr)) hr = v.GetCurrentTexturePalette(d, &palette);
    for (UINT i = 0; SUCCEEDED(hr) && i < _countof(streams); ++i) {
        auto &s = streams[i];
        if (rates & (1u << i)) hr = v.GetStreamSourceFreq(d, i, &s.frequency);
        if (SUCCEEDED(hr) && (sources & (1u << i)))
            hr = replace(s.buffer, [&](auto out) { return v.GetStreamSource(d, i, out, &s.offset, &s.stride); });
    }
    for (UINT i = 0; SUCCEEDED(hr) && i < _countof(textures); ++i)
        if (stages & (1u << i))
            hr = replace(textures[i], [&](auto out) { return v.GetTexture(d, samplerId(i), out); });
    return hr;
}

HRESULT Bindings::apply(IDirect3DDevice9 *d) const {
    auto &v = deviceTable;
    HRESULT hr = S_OK;
    if (hasFormat) hr = fvf ? v.SetFVF(d, fvf) : v.SetVertexDeclaration(d, declaration);
    if (hasVertex && SUCCEEDED(hr)) hr = v.SetVertexShader(d, vertex);
    if (hasPixel && SUCCEEDED(hr)) hr = v.SetPixelShader(d, pixel);
    if (hasIndices && SUCCEEDED(hr)) hr = v.SetIndices(d, indices);
    for (UINT i = 0; SUCCEEDED(hr) && i < _countof(streams); ++i) {
        const auto &s = streams[i];
        if (sources & (1u << i)) hr = v.SetStreamSource(d, i, s.buffer, s.offset, s.stride);
        if (SUCCEEDED(hr) && (rates & (1u << i))) hr = v.SetStreamSourceFreq(d, i, s.frequency);
    }
    if (hasPalette && SUCCEEDED(hr)) hr = v.SetCurrentTexturePalette(d, palette);
    for (UINT i = 0; SUCCEEDED(hr) && i < _countof(textures); ++i)
        if (stages & (1u << i)) hr = v.SetTexture(d, samplerId(i), textures[i]);
    return hr;
}

void Bindings::clear() {
    for (auto &s : streams)
        if (s.buffer) s.buffer->lpVtbl->Release(s.buffer);
    for (auto *t : textures)
        if (t) t->lpVtbl->Release(t);
    if (indices) indices->lpVtbl->Release(indices);
    if (declaration) declaration->lpVtbl->Release(declaration);
    if (vertex) vertex->lpVtbl->Release(vertex);
    if (pixel) pixel->lpVtbl->Release(pixel);
    __stosb(reinterpret_cast<BYTE *>(this), 0, sizeof(*this));
}
} // namespace rse_block
