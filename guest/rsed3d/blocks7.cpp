/**
 * Связывает блоки состояния Direct3D 7 с поверхностями DirectDraw.
 * Номер слота общий с командой HAL. Поколение проверяется в useBlock
 * до обращения к сохранённым привязкам, включая повторный Capture.
 */
#include "legacy7.hpp"
#include "blocks.hpp"

namespace rse7 {
namespace {
struct Textures {
    Surface *items[8];
    unsigned mask;

    void set(unsigned stage, Surface *s) {
        if (s) ++s->refs;
        drop(items[stage]);
        items[stage] = s;
        mask |= 1u << stage;
    }
    void capture() {
        for (unsigned i = 0; i < _countof(items); ++i)
            if (mask & (1u << i)) set(i, active->textures[i]);
    }
    void release() {
        for (auto &s : items) {
            drop(s);
            s = nullptr;
        }
        mask = 0;
    }
};
Textures pending, stored[blockLimit];
bool recording;

HRESULT save(DWORD type, DWORD *token) {
    const auto hr = saveBlock(type, token);
    if (FAILED(hr)) return hr;
    auto &slot = stored[*token % blockLimit];
    if (type == D3DSBT_ALL) {
        slot.mask = (1u << _countof(slot.items)) - 1;
        slot.capture();
    } else if (!type) {
        slot = pending;
        __stosb(reinterpret_cast<BYTE *>(&pending), 0, sizeof(pending));
        recording = false;
    }
    return hr;
}

HRESULT use(BlockOp action, DWORD token) {
    auto hr = useBlock(action, token);
    if (FAILED(hr)) return hr;
    auto &slot = stored[token % blockLimit];
    if (action == BlockOp::Free) slot.release();
    else if (action == BlockOp::Capture) slot.capture();
    else if (action == BlockOp::Apply) {
        for (unsigned i = 0; i < _countof(slot.items); ++i) {
            if (!(slot.mask & (1u << i))) continue;
            hr = bind(active, i, slot.items[i]);
            if (FAILED(hr)) return hr;
        }
    }
    return DD_OK;
}
}

bool recordTexture(DWORD stage, Surface *s) {
    if (recording) pending.set(stage, s);
    return recording;
}

void closeBlocks() {
    recording = false;
    pending.release();
    for (auto &slot : stored)
        if (slot.mask) slot.release();
    invalidateBlocks();
}

void connectBlocks() {
    using D = IDirect3DDevice7;
    auto &v = table<D>;
    v.BeginStateBlock = [](D *) {
        auto hr = startBlock();
        if (SUCCEEDED(hr)) recording = true;
        return hr;
    };
    v.EndStateBlock = [](D *, DWORD *out) { return save(0, out); };
    v.CreateStateBlock = [](D *, D3DSTATEBLOCKTYPE type, DWORD *out) {
        return type ? save(type, out) : DDERR_INVALIDPARAMS;
    };
    v.ApplyStateBlock = [](D *, DWORD token) { return use(BlockOp::Apply, token); };
    v.CaptureStateBlock = [](D *, DWORD token) { return use(BlockOp::Capture, token); };
    v.DeleteStateBlock = [](D *, DWORD token) { return use(BlockOp::Free, token); };
}
} // namespace rse7
