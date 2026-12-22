/**
 * Привязки ресурсов Direct3D 8 к внутреннему устройству RSE.
 * Учитывает смещение индексов версии 8 и разделение состояний текстур
 * на этапы конвейера и сэмплеры в версии 9.
 */
#include "legacy8.hpp"
#include "block_bindings.hpp"

namespace legacy8 {
UINT baseVertex;
void resetBase() { baseVertex = 0; }

static HRESULT WINAPI stream(D *d, UINT slot, Proxy<VB> *v, UINT stride) {
    return deviceTable.SetStreamSource(d->inner, slot, v ? v->inner : nullptr, 0, stride);
}
static HRESULT WINAPI readStream(D *d, UINT slot, Proxy<VB> **out, UINT *stride) {
    VB *v = nullptr;
    UINT offset;
    auto hr = deviceTable.GetStreamSource(d->inner, slot, &v, &offset, stride);
    return wrap(hr, v, out);
}
static HRESULT WINAPI indices(D *d, Proxy<IB> *i, UINT base) {
    if (base > INT_MAX)
        return D3DERR_INVALIDCALL;
    auto hr = deviceTable.SetIndices(d->inner, i ? i->inner : nullptr);
    if (SUCCEEDED(hr)) {
        if (auto *block = rse_block::recording) block->base = base;
        else baseVertex = base;
    }
    return hr;
}
static HRESULT WINAPI readIndices(D *d, Proxy<IB> **out, UINT *base) {
    if (!base)
        return D3DERR_INVALIDCALL;
    IB *i = nullptr;
    auto hr = deviceTable.GetIndices(d->inner, &i);
    if (SUCCEEDED(hr))
        *base = baseVertex;
    return wrap(hr, i, out);
}
static HRESULT WINAPI indexed(D *d, D3DPRIMITIVETYPE type, UINT first, UINT total, UINT start, UINT count) {
    return deviceTable.DrawIndexedPrimitive(d->inner, type, INT(baseVertex), first, total, start, count);
}
static HRESULT WINAPI texture(D *d, DWORD slot, Proxy<Texture> *t) {
    if (slot >= 8) return D3DERR_INVALIDCALL;
    return deviceTable.SetTexture(d->inner, slot,
                                  t ? reinterpret_cast<IDirect3DBaseTexture9 *>(t->inner) : nullptr);
}
static HRESULT WINAPI readTexture(D *d, DWORD slot, Proxy<Texture> **out) {
    if (slot >= 8) return D3DERR_INVALIDCALL;
    IDirect3DBaseTexture9 *t = nullptr;
    auto hr = deviceTable.GetTexture(d->inner, slot, &t);
    if (SUCCEEDED(hr) && t) {
        switch (t->lpVtbl->GetType(t)) {
        case D3DRTYPE_CUBETEXTURE:
            return wrap(hr, reinterpret_cast<Cube *>(t), reinterpret_cast<Proxy<Cube> **>(out));
        case D3DRTYPE_VOLUMETEXTURE:
            return wrap(hr, reinterpret_cast<Volume *>(t), reinterpret_cast<Proxy<Volume> **>(out));
        default:
            break;
        }
    }
    return wrap(hr, reinterpret_cast<Texture *>(t), out);
}
// D3DTSS_ADDRESSU..MAXANISOTROPY соответствуют D3DSAMP 1,2,4..10.
// ADDRESSW в версии 8 добавлен позже и имеет отдельный номер 25.
static unsigned sampler(DWORD key) {
    if (key == 25)
        return D3DSAMP_ADDRESSW;
    if (key >= 13 && key <= 21)
        return key <= 14 ? key - 12 : key - 11;
    return 0;
}
static HRESULT WINAPI setStage(D *d, DWORD slot, DWORD key, DWORD value) {
    if (slot >= 8) return D3DERR_INVALIDCALL;
    const auto s = sampler(key);
    return s ? deviceTable.SetSamplerState(d->inner, slot, D3DSAMPLERSTATETYPE(s), value)
             : deviceTable.SetTextureStageState(d->inner, slot, D3DTEXTURESTAGESTATETYPE(key), value);
}
static HRESULT WINAPI getStage(D *d, DWORD slot, DWORD key, DWORD *value) {
    if (slot >= 8) return D3DERR_INVALIDCALL;
    const auto s = sampler(key);
    return s ? deviceTable.GetSamplerState(d->inner, slot, D3DSAMPLERSTATETYPE(s), value)
             : deviceTable.GetTextureStageState(d->inner, slot, D3DTEXTURESTAGESTATETYPE(key), value);
}
static HRESULT WINAPI process(D *d, UINT first, UINT start, UINT count, Proxy<VB> *output, DWORD flags) {
    return deviceTable.ProcessVertices(d->inner, first, start, count, output ? output->inner : nullptr,
                                       nullptr, flags);
}
void initBindings(void **slots) {
    slots[74] = (void *)process;
    slots[60] = (void *)readTexture;
    slots[61] = (void *)texture;
    slots[62] = (void *)getStage;
    slots[63] = (void *)setStage;
    slots[71] = (void *)indexed;
    slots[83] = (void *)stream;
    slots[84] = (void *)readStream;
    slots[85] = (void *)indices;
    slots[86] = (void *)readIndices;
}
} // namespace legacy8
