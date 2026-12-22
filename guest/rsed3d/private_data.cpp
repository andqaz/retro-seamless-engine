/**
 * Хранилище данных по GUID для однопоточной гостевой очереди.
 * Запись исключается из списка до Release, поскольку вызываемый код
 * может повторно обратиться к ресурсам через COM.
 */
#include "private_data.hpp"
namespace metadata {
namespace {
struct Entry {
    Entry *next;
    void *owner;
    GUID key;
    DWORD size;
    IUnknown *object;
};
Entry *head;
Entry **find(void *owner, REFGUID key) {
    auto **slot = &head;
    while (*slot && ((*slot)->owner != owner || (*slot)->key != key))
        slot = &(*slot)->next;
    return slot;
}
void dispose(Entry *entry) {
    auto *object = entry->object;
    HeapFree(GetProcessHeap(), 0, entry);
    if (object)
        object->lpVtbl->Release(object);
}
} // namespace
HRESULT set(void *owner, REFGUID key, const void *data, DWORD size, DWORD flags) {
    if (!data || !size || size > 0xffffffffu - sizeof(Entry) || (flags & ~D3DSPD_IUNKNOWN) ||
        (flags && size != sizeof(IUnknown *)))
        return D3DERR_INVALIDCALL;
    auto *entry = static_cast<Entry *>(HeapAlloc(GetProcessHeap(), 0, sizeof(Entry) + size));
    if (!entry)
        return E_OUTOFMEMORY;
    entry->owner = owner;
    entry->key = key;
    entry->size = size;
    entry->object = flags ? static_cast<IUnknown *>(const_cast<void *>(data)) : nullptr;
    if (entry->object)
        entry->object->lpVtbl->AddRef(entry->object);
    else
        __movsb(reinterpret_cast<BYTE *>(entry + 1), static_cast<const BYTE *>(data), size);
    auto **slot = find(owner, key);
    auto *old = *slot;
    entry->next = old ? old->next : nullptr;
    *slot = entry;
    if (old)
        dispose(old);
    return D3D_OK;
}
HRESULT get(void *owner, REFGUID key, void *out, DWORD *size) {
    if (!size)
        return D3DERR_INVALIDCALL;
    auto *entry = *find(owner, key);
    if (!entry)
        return D3DERR_NOTFOUND;
    auto capacity = *size;
    *size = entry->size;
    if (!out || capacity < entry->size)
        return D3DERR_MOREDATA;
    if (entry->object) {
        auto *obj = entry->object;
        obj->lpVtbl->AddRef(obj);
        *static_cast<IUnknown **>(out) = obj;
    } else
        __movsb(static_cast<BYTE *>(out), reinterpret_cast<BYTE *>(entry + 1), entry->size);
    return D3D_OK;
}
HRESULT remove(void *owner, REFGUID key) {
    auto **slot = find(owner, key);
    auto *entry = *slot;
    if (!entry)
        return D3DERR_NOTFOUND;
    *slot = entry->next;
    dispose(entry);
    return D3D_OK;
}
void clear(void *owner) {
    auto **slot = &head;
    while (*slot) {
        auto *entry = *slot;
        if (entry->owner != owner) {
            slot = &entry->next;
            continue;
        }
        *slot = entry->next;
        dispose(entry);
        slot = &head;
    }
}
} // namespace metadata