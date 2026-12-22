// Связывает методы состояния IDirect3DDevice9 с очередью графического адаптера.
// Все структуры передаются по значению. Ответы читаются у реального устройства,
// поэтому Reset и исходные значения драйвера не требуют теневого кэша.
#include "client.hpp"

namespace {
template <typename T>
HRESULT get(RseD3dCommand op, T *out, unsigned index = 0, unsigned key = 0) {
    return readState(op, index, key, out, sizeof(T));
}
template <typename T>
HRESULT set(RseD3dCommand op, const T *value, unsigned index = 0) {
    const unsigned args[]{unsigned(op), index};
    return submit(args, 2, value, sizeof(T));
}
}

void initStates() {
    auto &v = deviceTable;
    using Device = IDirect3DDevice9;
    v.GetRenderState = [](Device *, D3DRENDERSTATETYPE key, DWORD *out) {
        return get(RD_RENDER, out, key);
    };
    v.GetSamplerState = [](Device *, DWORD stage, D3DSAMPLERSTATETYPE key, DWORD *out) {
        return get(RD_SAMPLER, out, stage, key);
    };
    v.GetTextureStageState = [](Device *, DWORD stage, D3DTEXTURESTAGESTATETYPE key, DWORD *out) {
        return get(RD_STAGE, out, stage, key);
    };
    v.GetTransform = [](Device *, D3DTRANSFORMSTATETYPE key, D3DMATRIX *out) {
        return get(RD_TRANSFORM, out, key);
    };
    v.MultiplyTransform = [](Device *, D3DTRANSFORMSTATETYPE key, const D3DMATRIX *m) {
        return set(RD_MULTIPLY, m, key);
    };
    v.SetMaterial = [](Device *, const D3DMATERIAL9 *m) { return set(RD_MATERIAL, m); };
    v.GetMaterial = [](Device *, D3DMATERIAL9 *m) { return get(RD_MATERIAL, m); };
    v.SetLight = [](Device *, DWORD slot, const D3DLIGHT9 *light) { return set(RD_LIGHT, light, slot); };
    v.GetLight = [](Device *, DWORD slot, D3DLIGHT9 *light) { return get(RD_LIGHT, light, slot); };
    v.LightEnable = [](Device *, DWORD slot, BOOL enabled) {
        return command(RD_ENABLE_LIGHT, slot, enabled != FALSE);
    };
    v.GetLightEnable = [](Device *, DWORD slot, BOOL *enabled) {
        return get(RD_ENABLE_LIGHT, enabled, slot);
    };
    v.SetScissorRect = [](Device *, const RECT *r) { return set(RD_SCISSOR, r); };
    v.GetScissorRect = [](Device *, RECT *r) { return get(RD_SCISSOR, r); };
    v.SetClipPlane = [](Device *, DWORD slot, const float *plane) {
        const unsigned args[]{RD_CLIP, slot};
        return submit(args, 2, plane, 4 * sizeof(float));
    };
    v.GetClipPlane = [](Device *, DWORD slot, float *plane) {
        return readState(RD_CLIP, slot, 0, plane, 4 * sizeof(float));
    };
}
