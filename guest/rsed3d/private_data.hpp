/**
 * Пользовательские данные ресурсов Direct3D 8/9. Привязка к конкретному
 * COM-объекту сохраняет изоляцию уровней текстур и отдельных поверхностей.
 * Все значения и ссылки IUnknown остаются в адресном пространстве гостя.
 */
#pragma once
#include "client.hpp"
namespace metadata {
/// Сохраняет копию данных или владеющую ссылку D3DSPD_IUNKNOWN.
HRESULT set(void *owner, REFGUID key, const void *data, DWORD size, DWORD flags);
/// Возвращает требуемый размер и копирует значение, добавляя ссылку на IUnknown.
HRESULT get(void *owner, REFGUID key, void *out, DWORD *size);
/// Освобождает запись или возвращает D3DERR_NOTFOUND.
HRESULT remove(void *owner, REFGUID key);
/// Вызывается при уничтожении ресурса до повторного использования слота.
void clear(void *owner);
/// Устанавливает типизированные методы таблицы для ресурса SDK.
template <class T, class V> void connect(V &v) {
    v.SetPrivateData = [](T *p, REFGUID id, const void *data, DWORD n, DWORD flags) {
        return set(p, id, data, n, flags);
    };
    v.GetPrivateData = [](T *p, REFGUID id, void *out, DWORD *n) { return get(p, id, out, n); };
    v.FreePrivateData = [](T *p, REFGUID id) { return remove(p, id); };
}
} // namespace metadata