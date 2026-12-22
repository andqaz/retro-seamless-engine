/**
 * Курсор устройства D3D8/9. Сохраняет копию изображения независимо от COM
 * и отправляет её вместе с Present. Вызовы мыши из потока ввода не используют
 * общую очередь команд и не меняют содержимое заднего буфера.
 */
#include "client.hpp"

namespace {
struct Sprite {
    unsigned width, height, hotX, hotY;
    DWORD pixels[cursorExtent * cursorExtent];
};
Sprite sprite;
CRITICAL_SECTION guard;
POINT position;
BOOL visible;
bool positioned, immediate;
HWND window;
bool windowed;

class Guard {
public:
    Guard() { EnterCriticalSection(&guard); }
    ~Guard() { LeaveCriticalSection(&guard); }
};

HRESULT WINAPI properties(IDirect3DDevice9 *, UINT x, UINT y, IDirect3DSurface9 *surface) {
    D3DSURFACE_DESC d{};
    if (!surface || FAILED(surface->lpVtbl->GetDesc(surface, &d)) ||
        d.Format != D3DFMT_A8R8G8B8 || x >= d.Width || y >= d.Height ||
        d.Width > cursorExtent || d.Height > cursorExtent)
        return D3DERR_INVALIDCALL;
    D3DLOCKED_RECT lock{};
    auto hr = surface->lpVtbl->LockRect(surface, &lock, nullptr, D3DLOCK_READONLY);
    if (FAILED(hr))
        return hr;
    {
        Guard held;
        sprite.width = d.Width;
        sprite.height = d.Height;
        sprite.hotX = x;
        sprite.hotY = y;
        for (unsigned row = 0; row < d.Height; ++row)
            __movsb(reinterpret_cast<BYTE *>(sprite.pixels + row * d.Width),
                    static_cast<BYTE *>(lock.pBits) + row * lock.Pitch, d.Width * 4);
    }
    return surface->lpVtbl->UnlockRect(surface);
}
} // namespace

void initCursor() {
    InitializeCriticalSection(&guard);
    deviceTable.SetCursorProperties = properties;
    deviceTable.SetCursorPosition = [](IDirect3DDevice9 *, int x, int y, DWORD flags) {
        Guard held;
        position = {x, y};
        positioned = true;
        immediate = (flags & D3DCURSOR_IMMEDIATE_UPDATE) != 0;
    };
    deviceTable.ShowCursor = [](IDirect3DDevice9 *, BOOL show) -> BOOL {
        Guard held;
        const BOOL previous = visible;
        visible = show != FALSE;
        return previous;
    };
}
void closeCursor() { DeleteCriticalSection(&guard); }

void resetCursor(HWND target, bool inWindow) {
    Guard held;
    window = target;
    windowed = inWindow;
    visible = FALSE;
    positioned = false;
    sprite.width = 0;
}

HRESULT presentCursor() {
    // При оконном выводе игра может полностью поручить движение курсора Windows.
    POINT mouse{};
    const bool tracked = window && GetCursorPos(&mouse) && ScreenToClient(window, &mouse);
    Guard held;
    if (!sprite.width)
        return presentSystemCursor(window);
    if (!visible)
        return command(RD_PRESENT);
    if (positioned) {
        mouse = position;
        if (windowed && window)
            ScreenToClient(window, &mouse);
    } else if (!tracked) {
        return command(RD_PRESENT);
    }
    // При отложенном позиционировании приложение управляет координатами,
    // поэтому положение фиксируется вместе с очередным кадром.
    const bool deferred = positioned && !windowed && !immediate;
    const unsigned args[]{unsigned(deferred ? RD_PRESENT : RD_CURSOR_PRESENT), unsigned(mouse.x) - sprite.hotX, unsigned(mouse.y) - sprite.hotY,
                          sprite.width, sprite.height, sprite.hotX, sprite.hotY};
    return submit(args, deferred ? 5 : 7, sprite.pixels, sprite.width * sprite.height * 4);
}
