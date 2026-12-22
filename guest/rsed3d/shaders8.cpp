/**
 * Создаёт программы Direct3D 8 и привязывает их к устройству D3D9.
 * Сопоставляет числовые дескрипторы с объектами программ и хранит исходную
 * декларацию для GetVertexShaderDeclaration. Устройство и очередь общие с D3D9.
 */
#include "declaration8.hpp"
#include "block_bindings.hpp"

namespace legacy8 {
namespace {
constexpr DWORD vertexTag = 0x80000000u, pixelTag = 0x40000000u;
struct Vertex {
    IDirect3DVertexDeclaration9 *layout;
    IDirect3DVertexShader9 *shader;
    DWORD original[maxTokens];
    UINT bytes, prefix;
};
Vertex vertices[128];
IDirect3DPixelShader9 *pixels[128];
DWORD currentVertex, currentPixel;
bool vertexBound;

template <class T, unsigned N> unsigned vacant(T *(&objects)[N]) {
    for (unsigned i = 1; i < N; ++i)
        if (!objects[i])
            return i;
    return 0;
}
Vertex *vertex(DWORD h) {
    const auto i = h ^ vertexTag;
    return i < _countof(vertices) && vertices[i].layout ? &vertices[i] : nullptr;
}
IDirect3DPixelShader9 *pixel(DWORD h) {
    const auto i = h ^ pixelTag;
    return i < _countof(pixels) ? pixels[i] : nullptr;
}

HRESULT WINAPI createVertex(D *d, const DWORD *tokens, const DWORD *code, DWORD *out, DWORD usage) {
    if (!tokens || !out || usage)
        return D3DERR_INVALIDCALL;
    *out = 0;
    Declaration declaration;
    const unsigned words = declaration.parse(tokens);
    if (!words || (!code && declaration.definitions))
        return D3DERR_INVALIDCALL;
    unsigned i = 1;
    while (i < _countof(vertices) && vertices[i].layout)
        ++i;
    if (i == _countof(vertices))
        return D3DERR_OUTOFVIDEOMEMORY;
    auto &v = vertices[i];
    v.prefix = 0;
    if (code) {
        const auto n = rse_program::length(code, rse_program::maxWords, rse_program::Vertex);
        const auto extra = declaration.count * 3 + declaration.definitions * 6;
        if (!n || code[0] != D3DVS_VERSION(1, 1) || n + extra > rse_program::maxWords)
            return D3DERR_INVALIDCALL;
        auto *converted = static_cast<DWORD *>(HeapAlloc(GetProcessHeap(), 0, (n + extra) * 4));
        if (!converted)
            return E_OUTOFMEMORY;
        converted[0] = code[0];
        declaration.emit(converted + 1);
        __movsd(converted + 1 + extra, code + 1, n - 1);
        auto hr = deviceTable.CreateVertexShader(d->inner, converted, &v.shader);
        HeapFree(GetProcessHeap(), 0, converted);
        if (FAILED(hr))
            return hr;
        v.prefix = extra;
    }
    auto hr = deviceTable.CreateVertexDeclaration(d->inner, declaration.elements, &v.layout);
    if (FAILED(hr)) {
        if (v.shader)
            v.shader->lpVtbl->Release(v.shader);
        v.shader = nullptr;
        return hr;
    }
    __movsd(v.original, tokens, words);
    v.bytes = words * 4;
    *out = vertexTag | i;
    return S_OK;
}
HRESULT WINAPI setVertex(D *d, DWORD h) {
    // D3D8 задаёт формат и шейдер одним вызовом. Повторный вызов с тем же
    // значением иначе дважды прерывает vCPU даже для соседних частей сетки.
    if (!rse_block::recording && vertexBound && currentVertex == h)
        return S_OK;
    auto *v = vertex(h);
    if (!v && (h & vertexTag) && !vertexBytes(h))
        return D3DERR_INVALIDCALL;
    auto hr = v   ? deviceTable.SetVertexDeclaration(d->inner, v->layout)
              : h ? deviceTable.SetFVF(d->inner, h)
                  : deviceTable.SetVertexDeclaration(d->inner, nullptr);
    if (SUCCEEDED(hr))
        hr = deviceTable.SetVertexShader(d->inner, v ? v->shader : nullptr);
    if (rse_block::recording) return hr;
    vertexBound = SUCCEEDED(hr);
    if (vertexBound)
        currentVertex = h;
    return hr;
}
HRESULT WINAPI createPixel(D *d, const DWORD *code, DWORD *out) {
    if (!code || !out || code[0] < D3DPS_VERSION(1, 1) || code[0] > D3DPS_VERSION(1, 4))
        return D3DERR_INVALIDCALL;
    *out = 0;
    auto i = vacant(pixels);
    if (!i)
        return D3DERR_OUTOFVIDEOMEMORY;
    auto hr = deviceTable.CreatePixelShader(d->inner, code, &pixels[i]);
    if (SUCCEEDED(hr))
        *out = pixelTag | i;
    return hr;
}
HRESULT WINAPI setPixel(D *d, DWORD h) {
    auto *p = pixel(h);
    if (h && !p)
        return D3DERR_INVALIDCALL;
    auto hr = deviceTable.SetPixelShader(d->inner, p);
    if (SUCCEEDED(hr) && !rse_block::recording)
        currentPixel = h;
    return hr;
}
template <bool vs> HRESULT WINAPI current(D *, DWORD *out) {
    if (!out)
        return D3DERR_INVALIDCALL;
    *out = vs ? currentVertex : currentPixel;
    return S_OK;
}
HRESULT WINAPI removePixel(D *d, DWORD h) {
    auto *p = pixel(h);
    if (!p || (currentPixel == h && FAILED(setPixel(d, 0))))
        return D3DERR_INVALIDCALL;
    p->lpVtbl->Release(p);
    pixels[h ^ pixelTag] = nullptr;
    return S_OK;
}
HRESULT WINAPI removeVertex(D *d, DWORD h) {
    auto *v = vertex(h);
    if (!v || (currentVertex == h && FAILED(setVertex(d, 0))))
        return D3DERR_INVALIDCALL;
    if (v->shader)
        v->shader->lpVtbl->Release(v->shader);
    v->layout->lpVtbl->Release(v->layout);
    v->layout = nullptr;
    v->shader = nullptr;
    return S_OK;
}
HRESULT WINAPI readDecl(D *, DWORD h, void *data, UINT *size) {
    auto *v = vertex(h);
    if (!v || !size)
        return D3DERR_INVALIDCALL;
    auto capacity = data ? *size : 0;
    *size = v->bytes;
    if (!data)
        return S_OK;
    if (capacity < v->bytes)
        return D3DERR_MOREDATA;
    __movsb(static_cast<BYTE *>(data), reinterpret_cast<const BYTE *>(v->original), v->bytes);
    return S_OK;
}
HRESULT WINAPI readPixel(D *, DWORD h, void *data, UINT *size) {
    auto *p = pixel(h);
    return p ? p->lpVtbl->GetFunction(p, data, size) : D3DERR_INVALIDCALL;
}
HRESULT WINAPI readVertex(D *, DWORD h, void *data, UINT *size) {
    auto *v = vertex(h);
    if (!v || !v->shader || !size)
        return D3DERR_INVALIDCALL;
    auto *s = v->shader;
    UINT n = 0;
    auto hr = s->lpVtbl->GetFunction(s, nullptr, &n);
    if (FAILED(hr) || n <= v->prefix * 4)
        return D3DERR_INVALIDCALL;
    auto capacity = data ? *size : 0;
    *size = n - v->prefix * 4;
    if (!data)
        return S_OK;
    if (capacity < *size)
        return D3DERR_MOREDATA;
    auto *tmp = static_cast<DWORD *>(HeapAlloc(GetProcessHeap(), 0, n));
    if (!tmp)
        return E_OUTOFMEMORY;
    hr = s->lpVtbl->GetFunction(s, tmp, &n);
    if (SUCCEEDED(hr)) {
        auto *dst = static_cast<DWORD *>(data);
        *dst = *tmp;
        __movsd(dst + 1, tmp + 1 + v->prefix, *size / 4 - 1);
    }
    HeapFree(GetProcessHeap(), 0, tmp);
    return hr;
}
} // namespace

void resetHandles() {
    vertexBound = false;
    currentVertex = currentPixel = 0;
}
void syncShaders(Device *d) {
    resetHandles();
    IDirect3DVertexDeclaration9 *layout = nullptr;
    IDirect3DPixelShader9 *shader = nullptr;
    deviceTable.GetVertexDeclaration(d, &layout);
    deviceTable.GetPixelShader(d, &shader);
    if (layout) {
        for (unsigned i = 1; i < _countof(vertices); ++i)
            if (vertices[i].layout == layout) currentVertex = vertexTag | i;
        layout->lpVtbl->Release(layout);
    } else {
        deviceTable.GetFVF(d, &currentVertex);
    }
    if (shader) {
        for (unsigned i = 1; i < _countof(pixels); ++i)
            if (pixels[i] == shader) currentPixel = pixelTag | i;
        shader->lpVtbl->Release(shader);
    }
}
void releaseHandles(D *d) {
    releaseBindings();
    resetHandles();
    for (unsigned i = 1; i < _countof(vertices); ++i) {
        if (vertices[i].layout)
            removeVertex(d, vertexTag | i);
        if (pixels[i])
            removePixel(d, pixelTag | i);
    }
}
void initShaders(void **table) {
    table[75] = (void *)createVertex;
    table[76] = (void *)setVertex;
    table[77] = (void *)current<true>;
    table[78] = (void *)removeVertex;
    table[81] = (void *)readDecl;
    table[82] = (void *)readVertex;
    table[87] = (void *)createPixel;
    table[88] = (void *)setPixel;
    table[89] = (void *)current<false>;
    table[90] = (void *)removePixel;
    table[93] = (void *)readPixel;
}
} // namespace legacy8
