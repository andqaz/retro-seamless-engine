/**
 * Аппаратные запросы Direct3D 9. Слоты принадлежат одному устройству VMM.
 * HAL возвращает готовность без ожидания. Данные передаются в гостя только
 * для типов с известным размером, без адресов и дескрипторов хоста.
 */
#include "d3d.hpp"

HRESULT RseD3d::gpuQuery(std::span<unsigned> p) {
    if (p.size() < 4 || p[2] >= queries_.size())
        return D3DERR_INVALIDCALL;
    auto &q = queries_[p[2]];
    if (p[0] == RD_QUERY) {
        if (!q || p.size() != 6 || p[4] != 4 || (p[3] & ~D3DGETDATA_FLUSH))
            return D3DERR_INVALIDCALL;
        DWORD result = 0;
        auto hr = q->GetData(&result, sizeof(result), p[3]);
        if (hr == S_OK)
            p[5] = result;
        return hr;
    }
    if (p.size() != 4)
        return D3DERR_INVALIDCALL;
    switch (GpuQueryOp(p[1])) {
    case GpuQueryOp::Create:
        if (q)
            return D3DERR_INVALIDCALL;
        if (p[3] != D3DQUERYTYPE_EVENT && p[3] != D3DQUERYTYPE_OCCLUSION)
            return D3DERR_NOTAVAILABLE;
        return device_->CreateQuery(D3DQUERYTYPE(p[3]), p[2] ? q.GetAddressOf() : nullptr);
    case GpuQueryOp::Issue:
        if (!q ||
            (p[3] != D3DISSUE_END && (p[3] != D3DISSUE_BEGIN || q->GetType() != D3DQUERYTYPE_OCCLUSION)))
            return D3DERR_INVALIDCALL;
        return q->Issue(p[3]);
    case GpuQueryOp::Free:
        if (!q)
            return D3DERR_INVALIDCALL;
        q.Reset();
        return S_OK;
    default:
        return D3DERR_INVALIDCALL;
    }
}
