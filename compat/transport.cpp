/**
 * Прямой вывод общей графической реализации RSE на окно Win32 через D3D9Ex.
 * Поддерживает один активный DirectDraw HAL, не запускает VMM и не копирует
 * обратный буфер в оперативную память при обычном Present.
 */
#include "frame_clock.hpp"
#include "../src/rse/d3d.hpp"
#include <span>
#include <bit>
#include "probe7.hpp"
#include "wide7.hpp"
#include "window_events.hpp"
#include "emperor_camera.hpp"

namespace {
HWND game{};
rse::DisplayEvents events;
unsigned width{}, height{};
unsigned requestedSize(const char* key,int metric,unsigned limit) {
    char text[12]{};
    const auto n=GetEnvironmentVariableA(key,text,sizeof(text));
    const unsigned desktop=GetSystemMetrics(metric);
    if(!n || n>=sizeof(text)) return desktop;
    char* end{};
    auto value=std::strtoul(text,&end,10);
    return !*end && value && value<=desktop && value<=limit ? value : desktop;
}
void place() {
    if (!IsWindow(game)) return;
    SetWindowLongW(game,GWL_STYLE,WS_POPUP|WS_VISIBLE);
    SetWindowPos(game,HWND_TOP,(GetSystemMetrics(SM_CXSCREEN)-int(width))/2,
                 (GetSystemMetrics(SM_CYSCREEN)-int(height))/2,width,height,SWP_FRAMECHANGED);
}
}
void nativeWindow(void *handle) {
    if (handle) {
        game=static_cast<HWND>(handle);
        if(!events.attach(game)) rse::mode("Window events",0,0,E_FAIL);
    }
}

void nativePacket(unsigned *packet) {
    // Устройство освобождается по RD_CLOSE до выгрузки драйвера. На выходе
    // процесса запрещено ждать потоки D3D из статического деструктора DLL.
    static auto *gpu = new RseD3d;
    static VgaPorts::GlFrame frame;
    static WideOutput wide;
    packet[2]=1;
    packet[3]=D3DERR_INVALIDCALL;
    if (packet[0]!=RGL_MAGIC || packet[1]<7 || packet[1]>RGL_WORDS ||
        packet[4]!=RGL_D3D9 || packet[5]!=packet[1]-6) return;
    std::span<unsigned> p(packet+6,packet[5]);
    if (p[0]==RD_OPEN && p.size()>=3) {
        char flag[8]{};
        const bool expand=GetEnvironmentVariableA("RSE_WIDE",flag,sizeof(flag)) && flag[0]=='1';
        height=p[2];
        const auto target=requestedSize("RSE_VIEW_WIDTH",SM_CXSCREEN,3840);
        const auto rows=requestedSize("RSE_VIEW_HEIGHT",SM_CYSCREEN,1536);
        width=wide.configure(p[1],height,target,rows,expand);
        p[1]=width;
        place();
    }
    if (p[0]==RD_PRESENT || p[0]==RD_SYSTEM_CURSOR || p[0]==RD_CURSOR_PRESENT) {
        if (!IsWindow(game)) game=GetActiveWindow();
        RECT client{};
        if (!GetClientRect(game,&client)) return;
        if (client.right!=LONG(width) || client.bottom!=LONG(height)) place();
        rse::startEmperorCamera();
        const bool sample=probe7::requested();
        if(sample) probe7::capture(*gpu,width,height,"rse-frame.bmp");
        const auto applied=gpu->enhanceWindow();
        rse::clock().wait();
        if(sample && applied==S_OK)probe7::capture(*gpu,width,height,"rse-enhanced.bmp");
        auto hr=gpu->presentWindow(game);
        static HRESULT previous=S_FALSE;
        if(applied!=previous) {
            rse::mode("Enhance9",width,height,applied);
            if(applied==S_OK)rse::mode("Runtime9",gpu->runtimeFeatures(),0,S_OK);
            previous=applied;
        }
        if (SUCCEEDED(hr)) rse::clock().finish();
        packet[3]=hr;
        return;
    }
    wide.adjust(p);
    probe7::projection(p);
    const auto hr=wide.execute(*gpu,frame,p);
    packet[3]=hr;
    if (p[0]==RD_OPEN) rse::mode("RSE HAL",width,height,hr);
    static unsigned errors{};
    if (FAILED(hr) && errors++<10) rse::mode("Rejected",p[0],unsigned(p.size()),hr);
}

void nativeDisplayMode(unsigned& w,unsigned& h) {
    w=requestedSize("RSE_VIEW_WIDTH",SM_CXSCREEN,3840);
    h=requestedSize("RSE_VIEW_HEIGHT",SM_CYSCREEN,1536);
    char flag[8]{};
    if(GetEnvironmentVariableA("RSE_WIDE",flag,sizeof(flag)) && flag[0]=='1' && w>h*4/3)
        w=h*4/3;
    if(w<640 || h<480 || w>screenExtent || h>1536)w=0;
}
