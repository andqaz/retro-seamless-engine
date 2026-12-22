// Ресурсы программируемого конвейера D3D9 на аппаратном устройстве хоста.
// Все токены и объявления копируются из пакета и проверяются до передачи HAL.
// Слоты принадлежат одному устройству и сохраняются при Reset.
#include "d3d.hpp"
#include "../../guest/rsed3d/protocol.h"
#include "../../guest/rsed3d/program_layout.h"
#include "../../guest/rsed3d/streams.hpp"
#include <d3dcompiler.h>
#include <cstring>

using namespace rse_program;

void RseD3d::clearPrograms() {
    boundLayout_ = 0;
    for (auto &slot : programs_)
        slot = {};
}

HRESULT RseD3d::program(std::span<unsigned> p) {
    if (p.size() < 3 || p[1] > Declaration || p[2] >= programs_.size())
        return D3DERR_INVALIDCALL;
    const unsigned kind = p[1], id = p[2];
    auto &slot = programs_[id];
    if (p[0] == RD_PROGRAM_CREATE) {
        if (!id || slot.vertex || slot.pixel || slot.layout || p.size() <= 4)
            return D3DERR_INVALIDCALL;
        const auto payload = p.subspan(3);
        if (kind == Declaration) {
            std::array<D3DVERTEXELEMENT9, maxElements + 1> items{};
            if (payload.size_bytes() > sizeof(items) || payload.size() % 2)
                return D3DERR_INVALIDCALL;
            std::memcpy(items.data(), payload.data(), payload.size_bytes());
            rse_stream::Layout layout;
            D3DVERTEXELEMENT9 packed[maxElements + 1];
            if (!layout.build(items.data(), unsigned(payload.size() / 2), packed))
                return D3DERR_INVALIDCALL;
            auto hr = device_->CreateVertexDeclaration(packed, &slot.layout);
            if (FAILED(hr))
                return hr;
            // POSITIONT допускается в упакованном потоке, но HAL может
            // отвергнуть его в нескольких потоках. Второй вариант нужен только для инстансинга.
            slot.elements.assign(items.begin(), items.begin() + payload.size() / 2);
            slot.step = layout.step;
            std::memcpy(slot.streams.data(), layout.bytes, sizeof(layout.bytes));
            return hr;
        }
        if (payload.size() > maxWords)
            return D3DERR_INVALIDCALL;
        std::vector<DWORD> code(payload.begin(), payload.end());
        if (length(code.data(), unsigned(code.size()), kind) != code.size())
            return D3DERR_INVALIDCALL;
        // Системный декодер получает точную длину до вызова API без аргумента размера.
        Ref<ID3DBlob> listing;
        if (FAILED(D3DDisassemble(code.data(), payload.size_bytes(), 0, nullptr, &listing)))
            return D3DERR_INVALIDCALL;
        if (kind == Vertex)
            return device_->CreateVertexShader(code.data(), &slot.vertex);
        return device_->CreatePixelShader(code.data(), &slot.pixel);
    }
    if (p.size() != 3 || (id && ((kind == Vertex && !slot.vertex) || (kind == Pixel && !slot.pixel) ||
                                 (kind == Declaration && !slot.layout))))
        return D3DERR_INVALIDCALL;
    if (p[0] == RD_PROGRAM_FREE) {
        if (!id)
            return D3DERR_INVALIDCALL;
        slot = {};
        return D3D_OK;
    }
    if (kind == Vertex)
        return device_->SetVertexShader(slot.vertex.Get());
    if (kind == Pixel)
        return device_->SetPixelShader(slot.pixel.Get());
    const auto hr = device_->SetVertexDeclaration(slot.layout.Get());
    if (SUCCEEDED(hr)) {
        boundLayout_ = id;
        stride_ = slot.step;
    }
    return hr;
}

HRESULT RseD3d::constants(std::span<unsigned> p) {
    const bool read = p[0] == RD_QUERY;
    if (p.size() <= (read ? 5u : 3u))
        return D3DERR_INVALIDCALL;
    const unsigned kind = p[read ? 2 : 1], first = p[read ? 3 : 2];
    auto data = p.subspan(read ? 5 : 3);
    if (data.size_bytes() > maxConstantBytes || (read && p[4] != data.size_bytes()))
        return D3DERR_INVALIDCALL;
    const auto count = unsigned(data.size()) / (kind == VertexB || kind == PixelB ? 1u : 4u);
    if (constantBytes(kind, first, count) != data.size_bytes())
        return D3DERR_INVALIDCALL;
    // Локальные типизированные массивы исключают запись через указатель гостя.
    auto transfer = [&]<typename T>(HRESULT (WINAPI IDirect3DDevice9::*get)(UINT, T *, UINT),
                                    HRESULT (WINAPI IDirect3DDevice9::*set)(UINT, const T *, UINT)) {
        T values[maxConstantBytes / sizeof(T)]{};
        auto *device = device_.Get();
        if (!read) {
            std::memcpy(values, data.data(), data.size_bytes());
            return (device->*set)(first, values, count);
        }
        HRESULT hr = (device->*get)(first, values, count);
        if (SUCCEEDED(hr))
            std::memcpy(data.data(), values, data.size_bytes());
        return hr;
    };
    using D = IDirect3DDevice9;
    switch (kind) {
    case VertexF:
        return transfer(&D::GetVertexShaderConstantF, &D::SetVertexShaderConstantF);
    case PixelF:
        return transfer(&D::GetPixelShaderConstantF, &D::SetPixelShaderConstantF);
    case VertexI:
        return transfer(&D::GetVertexShaderConstantI, &D::SetVertexShaderConstantI);
    case PixelI:
        return transfer(&D::GetPixelShaderConstantI, &D::SetPixelShaderConstantI);
    case VertexB:
        return transfer(&D::GetVertexShaderConstantB, &D::SetVertexShaderConstantB);
    case PixelB:
        return transfer(&D::GetPixelShaderConstantB, &D::SetPixelShaderConstantB);
    default:
        return D3DERR_INVALIDCALL;
    }
}
