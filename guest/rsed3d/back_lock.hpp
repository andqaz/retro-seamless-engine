/**
 * Синхронный доступ Direct3D 8/9 к основной поверхности при флаге
 * LOCKABLE_BACKBUFFER. Использует тот же обмен строками, что CopyRects.
 * Указатель в госте существует только от LockRect до UnlockRect.
 */
#pragma once
#include "client.hpp"

/// Состояние одной блокировки основной цепочки вывода RSE.
struct BackLock {
    IDirect3DSurface9 *copy;
    RECT area;
    bool enabled, readOnly;

    /// Освобождает временную поверхность при ошибке или последнем Release.
    void discard() {
        if (copy) {
            auto *old = copy;
            copy = nullptr;
            old->lpVtbl->Release(old);
        }
    }

    /// Копирует кадр в память гостя и возвращает смещение выбранной области.
    HRESULT lock(IDirect3DSurface9 *back, const D3DSURFACE_DESC &desc, D3DLOCKED_RECT *out,
                 const RECT *rect, DWORD flags) {
        if (!enabled || copy || inScene() || !out || desc.MultiSampleType ||
            flags & ~(D3DLOCK_READONLY | D3DLOCK_NOSYSLOCK | D3DLOCK_NO_DIRTY_UPDATE | D3DLOCK_DONOTWAIT))
            return D3DERR_INVALIDCALL;
        area = rect ? *rect : RECT{0, 0, LONG(desc.Width), LONG(desc.Height)};
        if (area.left < 0 || area.top < 0 || area.left >= area.right || area.top >= area.bottom ||
            UINT(area.right) > desc.Width || UINT(area.bottom) > desc.Height)
            return D3DERR_INVALIDCALL;
        readOnly = (flags & D3DLOCK_READONLY) != 0;
        IDirect3DSurface9 *temp = nullptr;
        auto hr = deviceTable.CreateOffscreenPlainSurface(nullptr, desc.Width, desc.Height,
                                                         desc.Format, D3DPOOL_SYSTEMMEM, &temp, nullptr);
        if (FAILED(hr))
            return hr;
        hr = deviceTable.GetRenderTargetData(nullptr, back, temp);
        if (SUCCEEDED(hr))
            hr = temp->lpVtbl->LockRect(temp, out, &area, flags);
        if (SUCCEEDED(hr))
            copy = temp;
        else
            temp->lpVtbl->Release(temp);
        return hr;
    }

    /// Записывает только изменяемый прямоугольник и снимает блокировку даже при ошибке HAL.
    HRESULT unlock(IDirect3DSurface9 *back) {
        if (!copy)
            return D3DERR_INVALIDCALL;
        auto *temp = copy;
        copy = nullptr;
        auto hr = temp->lpVtbl->UnlockRect(temp);
        if (SUCCEEDED(hr) && !readOnly) {
            POINT offset{area.left, area.top};
            hr = deviceTable.UpdateSurface(nullptr, temp, &area, back, &offset);
        }
        temp->lpVtbl->Release(temp);
        return hr;
    }
};
