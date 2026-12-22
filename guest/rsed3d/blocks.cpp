/**
 * Управление блоками состояний Direct3D 7–9.
 * В версиях 7/8 старые дескрипторы отсекаются счётчиком поколений,
 * в версии 9 объект COM удерживает устройство до последнего Release.
 */
#include "block_bindings.hpp"
#include "legacy8.hpp"
#include "blocks.hpp"

namespace {
using State = IDirect3DStateBlock9;
IDirect3DStateBlock9Vtbl methods;
struct Block {
    State api;
    DWORD token;
    ULONG refs;
    IDirect3DDevice9 *device;
    rse_block::Bindings bindings;
};
Block slots[blockLimit];
rse_block::Bindings pending;
DWORD generation;
HRESULT operation(BlockOp op, unsigned id, DWORD type = 0) { return command(RD_BLOCK, op, id, type); }
Block *block(State *s) { return reinterpret_cast<Block *>(s); }
HRESULT store(IDirect3DDevice9 *device, DWORD type, DWORD *token) {
    auto hr = saveBlock(type, token);
    if (FAILED(hr)) return hr;
    auto &b = slots[*token % blockLimit];
    b.device = device;
    if (type) {
        b.bindings.select(type);
        hr = b.bindings.capture(device);
        if (FAILED(hr)) {
            operation(BlockOp::Free, *token % blockLimit);
            b.bindings.clear();
            b.device = nullptr;
            b.token = *token = 0;
        }
    } else {
        // Передаём владение без дополнительных AddRef и без зависимости от CRT.
        __movsb(reinterpret_cast<BYTE *>(&b.bindings), reinterpret_cast<const BYTE *>(&pending), sizeof(pending));
        __stosb(reinterpret_cast<BYTE *>(&pending), 0, sizeof(pending));
        rse_block::recording = nullptr;
    }
    return hr;
}
HRESULT make(IDirect3DDevice9 *device, DWORD type, State **out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out = nullptr;
    DWORD token;
    const auto hr = store(device, type, &token);
    if (FAILED(hr)) return hr;
    auto &b = slots[token % blockLimit];
    b.api.lpVtbl = &methods;
    b.refs = 1;
    retainDevice();
    *out = &b.api;
    return S_OK;
}
} // namespace
HRESULT startBlock() { return operation(BlockOp::Begin, 0); }
HRESULT saveBlock(DWORD type, DWORD *handle) {
    if (!handle || type > D3DSBT_VERTEXSTATE)
        return D3DERR_INVALIDCALL;
    *handle = 0;
    for (unsigned id = 1; id < blockLimit; ++id) {
        if (slots[id].token)
            continue;
        auto hr = operation(type ? BlockOp::Create : BlockOp::End, id, type);
        if (SUCCEEDED(hr))
            *handle = slots[id].token = ++generation * blockLimit + id;
        return hr;
    }
    return D3DERR_OUTOFVIDEOMEMORY;
}
HRESULT useBlock(BlockOp op, DWORD handle) {
    const auto id = handle % blockLimit;
    auto &b = slots[id];
    if (!handle || b.token != handle || b.refs)
        return D3DERR_INVALIDCALL;
    auto hr = operation(op, id);
    if (FAILED(hr)) return hr;
    if (op == BlockOp::Free) {
        b.bindings.clear();
        b.device = nullptr;
        b.token = 0;
    } else if (b.device) {
        if (op == BlockOp::Capture) {
            if (b.bindings.hasIndices) b.bindings.base = legacy8::baseVertex;
            return b.bindings.capture(b.device);
        }
        if (op == BlockOp::Apply) {
            hr = b.bindings.apply(b.device);
            if (b.bindings.hasIndices && SUCCEEDED(hr)) legacy8::baseVertex = b.bindings.base;
            legacy8::syncShaders(b.device);
        }
    }
    return hr;
}
bool blocksHeld() {
    if (rse_block::recording) return true;
    for (const auto &b : slots)
        if (b.refs)
            return true;
    return false;
}
void invalidateBlocks() {
    if (rse_block::recording) {
        rse_block::recording = nullptr;
        pending.clear();
    }
    for (auto &b : slots) {
        if (b.refs) continue;
        b.token = 0;
        if (b.device) {
            b.bindings.clear();
            b.device = nullptr;
        }
    }
}
HRESULT legacy8::saveBindings(Device *d, DWORD type, DWORD *token) {
    const auto hr = store(d, type, token);
    if (SUCCEEDED(hr) && type == D3DSBT_ALL)
        slots[*token % blockLimit].bindings.base = baseVertex;
    return hr;
}
void legacy8::releaseBindings() {
    if (rse_block::recording) {
        rse_block::recording = nullptr;
        pending.clear();
    }
    for (auto &b : slots) {
        if (!b.refs && b.device) {
            operation(BlockOp::Free, unsigned(&b - slots));
            b.bindings.clear();
            b.device = nullptr;
            b.token = 0;
        }
    }
}

void initBlocks() {
    methods.QueryInterface = [](State *s, REFIID id, void **out) { return query(s, id, out); };
    methods.AddRef = [](State *s) { return ++block(s)->refs; };
    methods.Release = [](State *s) {
        auto *b = block(s);
        if (--b->refs)
            return b->refs;
        operation(BlockOp::Free, unsigned(b - slots));
        b->bindings.clear();
        b->device = nullptr;
        b->token = 0;
        releaseDevice();
        return 0ul;
    };
    methods.GetDevice = [](State *, IDirect3DDevice9 **out) {
        if (!out)
            return D3DERR_INVALIDCALL;
        *out = retainDevice();
        return S_OK;
    };
    methods.Capture = [](State *s) {
        auto *b = block(s);
        const auto hr = operation(BlockOp::Capture, unsigned(b - slots));
        return FAILED(hr) ? hr : b->bindings.capture(b->device);
    };
    methods.Apply = [](State *s) {
        auto *b = block(s);
        const auto hr = operation(BlockOp::Apply, unsigned(b - slots));
        return FAILED(hr) ? hr : b->bindings.apply(b->device);
    };
    deviceTable.BeginStateBlock = [](IDirect3DDevice9 *) {
        const auto hr = startBlock();
        if (SUCCEEDED(hr)) rse_block::recording = &pending;
        return hr;
    };
    deviceTable.EndStateBlock = [](IDirect3DDevice9 *d, State **out) { return make(d, 0, out); };
    deviceTable.CreateStateBlock = [](IDirect3DDevice9 *d, D3DSTATEBLOCKTYPE type, State **out) {
        return type ? make(d, type, out) : D3DERR_INVALIDCALL;
    };
}
