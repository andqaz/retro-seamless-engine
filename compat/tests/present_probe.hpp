/**
 * Диагностический захват видимой области оверлея после DWM Flush.
 * Только для отдельной сборки RSE_PRESENT_PROBE. Не читает фон вне окна игры.
 */
#pragma once
#include <fstream>
#include <vector>
namespace rse::test {
/// Записывает BGRX для сравнения с PNG текущего Present. При потере фокуса пропускает кадр.
inline void presented(HWND game,HWND output,const RECT& bounds,const std::filesystem::path& folder,unsigned index) {
    DwmFlush();
    DwmFlush();
    if(GetForegroundWindow()!=game || !IsWindowVisible(output))return;
    int w=bounds.right-bounds.left,h=bounds.bottom-bounds.top;
    BITMAPINFO info{};
    auto& header=info.bmiHeader;
    header.biSize=sizeof(header);
    header.biWidth=w;
    header.biHeight=-h;
    header.biPlanes=1;
    header.biBitCount=32;
    HDC screen=GetDC(nullptr);
    HDC memory=CreateCompatibleDC(screen);
    void* pixels{};
    HBITMAP dib=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
    if(memory && dib) {
        auto old=SelectObject(memory,dib);
        if(BitBlt(memory,0,0,w,h,screen,bounds.left,bounds.top,SRCCOPY|CAPTUREBLT) &&
           GdiFlush() && GetForegroundWindow()==game) {
            std::ofstream out(folder/(L"present-"+std::to_wstring(index)+L".bgrx"),std::ios::binary);
            out.write(static_cast<const char*>(pixels),std::streamsize(w)*h*4);
        }
        SelectObject(memory,old);
    }
    if(dib)DeleteObject(dib);
    if(memory)DeleteDC(memory);
    ReleaseDC(nullptr,screen);
}
}
