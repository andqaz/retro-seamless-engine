/**
 * Аппаратный инстансинг D3D9Ex. Вход содержит частоты, нормализованные индексы
 * и плотные данные активных потоков. Размеры определяются по ранее проверенной
 * декларации. Состояние обычного DrawUP восстанавливается и при ошибке HAL.
 */
#include "d3d.hpp"
#include <cstring>
namespace {
template <class T> HRESULT uploadStream(T *buffer, std::span<const unsigned> words) {
    void *dst = nullptr;
    auto hr = buffer->Lock(0, UINT(words.size_bytes()), &dst, D3DLOCK_DISCARD);
    if (FAILED(hr))
        return hr;
    std::memcpy(dst, words.data(), words.size_bytes());
    return buffer->Unlock();
}
} // namespace

HRESULT RseD3d::instances(std::span<const unsigned> p) {
    auto &slot = programs_[boundLayout_];
    const unsigned header = 4 + unsigned(slot.streams.size());
    if (slot.elements.empty() || !slot.streams[0] || p.size() <= header || p.size() > RGL_WORDS - 6 ||
        !p[3] || p[3] > 65536 || !p[4] || p[4] > maxInstances)
        return D3DERR_INVALIDCALL;
    const unsigned count = vertexCount(p[1], p[2]);
    if (!count || count >= p.size() - header)
        return D3DERR_INVALIDCALL;
    auto indices = p.subspan(header, count);
    for (auto value : indices)
        if (value >= p[3])
            return D3DERR_INVALIDCALL;
    auto vertices = p.subspan(header + count);
    unsigned offsets[16], used = 0;
    for (unsigned i = 0; i < slot.streams.size(); ++i) {
        unsigned bytes = slot.streams[i], rate = p[4 + i];
        if (!bytes) {
            if (rate)
                return D3DERR_INVALIDCALL;
            continue;
        }
        if (rate > maxInstances)
            return D3DERR_INVALIDCALL;
        unsigned records = i && rate ? 1 + (p[4] - 1) / rate : p[3];
        offsets[i] = used;
        used += bytes * records;
    }
    if (vertices.size_bytes() != used)
        return D3DERR_INVALIDCALL;
    Ref<IDirect3DVertexShader9> shader;
    if (FAILED(device_->GetVertexShader(&shader)) || !shader)
        return D3DERR_INVALIDCALL;
    // Один динамический буфер обслуживает несколько потоков с разными смещениями.
    constexpr DWORD usage = D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY;
    HRESULT hr = S_OK;
    if (!slot.original)
        hr = device_->CreateVertexDeclaration(slot.elements.data(), &slot.original);
    if (SUCCEEDED(hr) && !instanceVertices_)
        hr = device_->CreateVertexBuffer(RGL_WORDS * 4, usage, 0, D3DPOOL_DEFAULT, &instanceVertices_,
                                         nullptr);
    if (SUCCEEDED(hr) && !instanceIndices_)
        hr = device_->CreateIndexBuffer(65535 * 3 * 4, usage, D3DFMT_INDEX32, D3DPOOL_DEFAULT,
                                        &instanceIndices_, nullptr);
    if (SUCCEEDED(hr))
        hr = uploadStream(instanceVertices_.Get(), vertices);
    if (SUCCEEDED(hr))
        hr = uploadStream(instanceIndices_.Get(), indices);
    if (FAILED(hr))
        return hr;
    hr = device_->SetVertexDeclaration(slot.original.Get());
    if (SUCCEEDED(hr))
        hr = device_->SetIndices(instanceIndices_.Get());
    for (unsigned i = 0; i < slot.streams.size() && SUCCEEDED(hr); ++i) {
        if (!slot.streams[i])
            continue;
        hr = device_->SetStreamSource(i, instanceVertices_.Get(), offsets[i], slot.streams[i]);
        if (SUCCEEDED(hr) && p[4 + i])
            hr = device_->SetStreamSourceFreq(
                i, (i ? D3DSTREAMSOURCE_INSTANCEDATA : D3DSTREAMSOURCE_INDEXEDDATA) | p[4 + i]);
    }
    if (SUCCEEDED(hr))
        hr = device_->DrawIndexedPrimitive(D3DPRIMITIVETYPE(p[1]), 0, 0, p[3], 0, p[2]);
    auto restore = [&](HRESULT result) {
        if (FAILED(result) && SUCCEEDED(hr))
            hr = result;
    };
    for (unsigned i = 0; i < slot.streams.size(); ++i) {
        if (!slot.streams[i])
            continue;
        restore(device_->SetStreamSourceFreq(i, 1));
        restore(device_->SetStreamSource(i, nullptr, 0, 0));
    }
    restore(device_->SetIndices(nullptr));
    restore(device_->SetVertexDeclaration(slot.layout.Get()));
    return hr;
}