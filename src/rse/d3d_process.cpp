/**
 * Выполняет ProcessVertices через текущее устройство Direct3D 9Ex.
 * Использует упакованный вход из гостя и возвращает только диапазон
 * назначения. Временная привязка не меняет потоки последующих вызовов.
 */
#include "d3d.hpp"
#include <cstring>

namespace {
HRESULT transfer(IDirect3DVertexBuffer9 *buffer, std::span<unsigned> words, bool read) {
    void *data = nullptr;
    auto hr = buffer->Lock(0, UINT(words.size_bytes()), &data, read ? D3DLOCK_READONLY : 0);
    if (FAILED(hr))
        return hr;
    if (read)
        std::memcpy(words.data(), data, words.size_bytes());
    else
        std::memcpy(data, words.data(), words.size_bytes());
    return buffer->Unlock();
}
} // namespace

HRESULT RseD3d::processVertices(std::span<unsigned> packet) {
    constexpr unsigned header = 6;
    if (recording_ || !stride_ || packet.size() <= header || packet.size() > RGL_WORDS - 6)
        return D3DERR_INVALIDCALL;
    const unsigned count = packet[2], fvf = packet[3], flags = packet[4], id = packet[5];
    if (!count || (flags & ~D3DPV_DONOTCOPYDATA) || id >= programs_.size())
        return D3DERR_INVALIDCALL;
    const auto &layout = programs_[id];
    const unsigned step = id ? layout.step : vertexBytes(fvf);
    if (!step || (id && (!layout.layout || layout.streams[0] != step)) ||
        (!id && (fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZRHW) ||
        uint64_t(count) * (stride_ + step) != packet.subspan(header).size_bytes())
        return D3DERR_INVALIDCALL;
    auto input = packet.subspan(header, count * stride_ / 4);
    auto output = packet.subspan(header + input.size());
    Ref<IDirect3DVertexBuffer9> src, dst, old;
    UINT offset = 0, oldStride = 0;
    auto hr = device_->GetStreamSource(0, &old, &offset, &oldStride);
    if (SUCCEEDED(hr))
        hr = device_->CreateVertexBuffer(UINT(input.size_bytes()), 0, 0, D3DPOOL_SYSTEMMEM, &src, nullptr);
    if (SUCCEEDED(hr))
        hr = device_->CreateVertexBuffer(UINT(output.size_bytes()), 0, vertexBytes(fvf) == step ? fvf : 0,
                                         D3DPOOL_SYSTEMMEM, &dst, nullptr);
    if (SUCCEEDED(hr)) hr = transfer(src.Get(), input, false);
    if (SUCCEEDED(hr)) hr = transfer(dst.Get(), output, false);
    if (SUCCEEDED(hr)) hr = device_->SetStreamSource(0, src.Get(), 0, stride_);
    if (FAILED(hr)) return hr;
    // В чистом аппаратном режиме D3D9Ex возвращал S_OK, но терял
    // компоненты YZW результата VS 3.0 при обратном чтении в SYSTEMMEM.
    const auto previous = device_->GetSoftwareVertexProcessing();
    if (!previous)
        hr = device_->SetSoftwareVertexProcessing(TRUE);
    if (SUCCEEDED(hr)) {
        hr = device_->ProcessVertices(0, 0, count, dst.Get(), layout.layout.Get(), flags);
        if (!previous) {
            const auto restoreMode = device_->SetSoftwareVertexProcessing(FALSE);
            if (FAILED(restoreMode)) hr = restoreMode;
        }
    }
    const auto restored = device_->SetStreamSource(0, old.Get(), offset, oldStride);
    if (FAILED(hr)) return hr;
    if (FAILED(restored)) return restored;
    return transfer(dst.Get(), output, true);
}
