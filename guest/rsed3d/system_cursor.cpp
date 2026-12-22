/**
 * Преобразует видимый указатель Windows 98 в ARGB для развёртки RSE.
 * Изображение GDI не попадает в буфер D3D автоматически. Снимок обновляется
 * при смене дескриптора курсора, объекты GDI остаются внутри гостя.
 */
#include "client.hpp"

namespace {
struct Icon {
    HCURSOR handle;
    DWORD hotX, hotY, width, height, sampled;
    DWORD pixels[cursorExtent * cursorExtent];
};
Icon icon;

bool rasterize(HCURSOR cursor) {
    ICONINFO info{};
    if (!GetIconInfo(cursor, &info))
        return false;
    // У монохромного курсора AND и XOR расположены друг над другом.
    BITMAP source{};
    const bool color = info.hbmColor != nullptr;
    const auto size = GetObjectA(color ? info.hbmColor : info.hbmMask, sizeof(source), &source);
    if (info.hbmColor)
        DeleteObject(info.hbmColor);
    if (info.hbmMask)
        DeleteObject(info.hbmMask);
    const int width = source.bmWidth;
    const int height = color ? source.bmHeight : source.bmHeight / 2;
    if (size != int(sizeof(source)) || width <= 0 || height <= 0 ||
        unsigned(width) > cursorExtent || unsigned(height) > cursorExtent ||
        info.xHotspot >= unsigned(width) || info.yHotspot >= unsigned(height))
        return false;
    BITMAPINFO bitmap{};
    bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap.bmiHeader.biWidth = width;
    bitmap.bmiHeader.biHeight = -2 * height;
    bitmap.bmiHeader.biPlanes = 1;
    bitmap.bmiHeader.biBitCount = 32;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc)
        return false;
    void *data = nullptr;
    auto dib = CreateDIBSection(dc, &bitmap, DIB_RGB_COLORS, &data, nullptr, 0);
    const auto old = dib ? SelectObject(dc, dib) : nullptr;
    const bool ok = old && PatBlt(dc, 0, 0, width, height, BLACKNESS) &&
                    PatBlt(dc, 0, height, width, height, WHITENESS) &&
                    DrawIconEx(dc, 0, 0, cursor, width, height, 0, nullptr, DI_NORMAL) &&
                    DrawIconEx(dc, 0, height, cursor, width, height, 0, nullptr, DI_NORMAL);
    if (old)
        SelectObject(dc, old);
    if (ok) {
        // Win98 рисует через маску AND/XOR. Прозрачность сохраняет оба фона.
        auto *bits = static_cast<const DWORD *>(data);
        for (int i = 0; i < width * height; ++i) {
            const DWORD black = bits[i] & 0xffffff;
            const DWORD white = bits[i + width * height] & 0xffffff;
            icon.pixels[i] = (black ^ white) == 0xffffff ? black : black | 0xff000000;
        }
        icon.hotX = info.xHotspot;
        icon.hotY = info.yHotspot;
        icon.width = width;
        icon.height = height;
        icon.sampled = GetTickCount();
        icon.handle = cursor;
    }
    if (dib)
        DeleteObject(dib);
    DeleteDC(dc);
    return ok;
}
} // namespace

HRESULT presentSystemCursor(HWND window, bool standalone) {
    CURSORINFO cursor{};
    cursor.cbSize = sizeof(cursor);
    RECT client{};
    if (!window || !GetCursorInfo(&cursor) || !(cursor.flags & CURSOR_SHOWING) || !cursor.hCursor ||
        !GetClientRect(window, &client) || !ScreenToClient(window, &cursor.ptScreenPos) ||
        !PtInRect(&client, cursor.ptScreenPos)) {
        icon.handle = nullptr;
        return command(standalone ? RD_2D_CURSOR : RD_PRESENT);
    }
    // Дескриптор USER может быть использован повторно без смены номера.
    constexpr DWORD refreshMs = 100;
    if ((icon.handle != cursor.hCursor || GetTickCount() - icon.sampled >= refreshMs) &&
        !rasterize(cursor.hCursor))
        return command(standalone ? RD_2D_CURSOR : RD_PRESENT);
    unsigned args[]{unsigned(standalone ? RD_2D_CURSOR : RD_SYSTEM_CURSOR),
                          unsigned(cursor.ptScreenPos.x) - icon.hotX,
                          unsigned(cursor.ptScreenPos.y) - icon.hotY,
                          icon.width, icon.height, icon.hotX, icon.hotY};
    const unsigned bytes = icon.width * icon.height * sizeof(DWORD);
    const auto result = submit(args, 7, icon.pixels, bytes);
    // Предыдущее поколение VMM отклоняет новый код до вызова Present.
    if (!standalone && result == D3DERR_INVALIDCALL) {
        args[0] = RD_CURSOR_PRESENT;
        return submit(args, 7, icon.pixels, bytes);
    }
    return result;
}
