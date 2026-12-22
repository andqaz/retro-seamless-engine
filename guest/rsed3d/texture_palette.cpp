/**
 * Палитры двухмерных текстур Direct3D 8 и 9.
 *
 * Хранит индексы в гостевом формате и передаёт HAL полосы ARGB.
 * Для всех этапов текстурирования используется одна активная палитра.
 */
#include "block_bindings.hpp"
#include "texture_slots.hpp"

namespace {
constexpr unsigned entries = 256, paletteCount = 65536;
using Palette = PALETTEENTRY[entries];
Palette *palettes[paletteCount];
unsigned current;

HRESULT WINAPI setEntries(IDirect3DDevice9 *, UINT index, const PALETTEENTRY *data) {
    if (!data || index >= paletteCount)
        return D3DERR_INVALIDCALL;
    auto *next = static_cast<Palette *>(HeapAlloc(GetProcessHeap(), 0, sizeof(Palette)));
    if (!next)
        return E_OUTOFMEMORY;
    __movsb(reinterpret_cast<BYTE *>(next), reinterpret_cast<const BYTE *>(data), sizeof(Palette));
    auto *previous = palettes[index];
    palettes[index] = next;
    if (index == current) {
        const auto hr = refreshIndexedTextures();
        if (FAILED(hr)) {
            palettes[index] = previous;
            HeapFree(GetProcessHeap(), 0, next);
            const auto rollback = refreshIndexedTextures();
            return FAILED(rollback) ? rollback : hr;
        }
    }
    if (previous)
        HeapFree(GetProcessHeap(), 0, previous);
    return S_OK;
}

HRESULT WINAPI getEntries(IDirect3DDevice9 *, UINT index, PALETTEENTRY *out) {
    if (!out || index >= paletteCount)
        return D3DERR_INVALIDCALL;
    if (palettes[index])
        __movsb(reinterpret_cast<BYTE *>(out), reinterpret_cast<const BYTE *>(palettes[index]), sizeof(Palette));
    else
        __stosb(reinterpret_cast<BYTE *>(out), 255, sizeof(Palette));
    return S_OK;
}

HRESULT WINAPI selectPalette(IDirect3DDevice9 *, UINT index) {
    if (index >= paletteCount)
        return D3DERR_INVALIDCALL;
    if (auto *block = rse_block::recording) {
        block->hasPalette = true;
        block->palette = index;
        return S_OK;
    }
    if (index == current)
        return S_OK;
    const auto previous = current;
    current = index;
    const auto hr = refreshIndexedTextures();
    if (FAILED(hr)) {
        current = previous;
        const auto rollback = refreshIndexedTextures();
        return FAILED(rollback) ? rollback : hr;
    }
    return S_OK;
}
} // namespace

void initTexturePalettes() {
    deviceTable.SetPaletteEntries = setEntries;
    deviceTable.GetPaletteEntries = getEntries;
    deviceTable.SetCurrentTexturePalette = selectPalette;
    deviceTable.GetCurrentTexturePalette = [](IDirect3DDevice9 *, UINT *out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = current;
        return S_OK;
    };
}

void resetTexturePalettes() {
    current = 0;
    for (auto &palette : palettes) {
        if (palette)
            HeapFree(GetProcessHeap(), 0, palette);
        palette = nullptr;
    }
}

HRESULT uploadIndexed(Texture &texture, unsigned level) {
    const auto &layout = texture.layout;
    const auto &mip = layout.level[level];
    const auto &base = layout.level[texture.lod];
    // Ограниченная полоса позволяет обновлять и 2048x2048 без второго
    // полного экземпляра текстуры в памяти гостя.
    static DWORD stripe[65536];
    const unsigned capacity = _countof(stripe) / mip.width;
    const auto *palette = palettes[current];
    DWORD colors[entries];
    for (unsigned i = 0; i < entries; ++i) {
        if (!palette) {
            colors[i] = 0xffffffff;
            continue;
        }
        const auto &p = (*palette)[i];
        colors[i] = DWORD(p.peFlags) << 24 | DWORD(p.peRed) << 16 | DWORD(p.peGreen) << 8 | p.peBlue;
    }
    for (unsigned first = 0; first < mip.height;) {
        const auto rows = (mip.height - first < capacity) ? mip.height - first : capacity;
        for (unsigned y = 0; y < rows; ++y) {
            const BYTE *src = texture.data + mip.offset + (first + y) * mip.pitch;
            DWORD *dst = stripe + y * mip.width;
            for (unsigned x = 0; x < mip.width; ++x, src += layout.element) {
                const DWORD color = colors[src[0]];
                dst[x] = layout.element == 1 ? color : (color & 0xffffff) | DWORD(src[1]) << 24;
            }
        }
        const unsigned args[]{RD_MIP_ROWS, unsigned(&texture - slots), base.width, base.height,
                              layout.count - texture.lod, level - texture.lod, D3DFMT_A8R8G8B8, first, rows};
        const auto hr = submit(args, _countof(args), stripe, rows * mip.width * 4);
        if (FAILED(hr))
            return hr;
        texture.uploaded = true;
        first += rows;
    }
    return S_OK;
}
