/**
 * Диагностика кадров в локальных сборках движков. Запись PNG выполняется
 * только в отдельном сеансе, отдельно от измерений времени вывода.
 */
#define NOMINMAX
#include <windows.h>
#include <gl/GL.h>
#include "../tests/compare_gl.hpp"
#include "film.hpp"
#include <cstdio>
#include <cstdlib>
#include <chrono>
#pragma comment(lib,"opengl32.lib")
#pragma comment(lib,"gdi32.lib")
extern "C" void RsePresent(){
    using Clock=std::chrono::steady_clock;
    static auto last=Clock::now();
    static int frame=0;
    static auto out=std::getenv("RSE_DIAG");
    static const bool apply=std::getenv("RSE_POSE") && !std::getenv("RSE_NO_FILM");
    if(!out && !apply)return;
    auto hwnd=WindowFromDC(wglGetCurrentDC());
    if(!hwnd)return;
    if(apply){
        static thread_local rse::bsp::Film film;
        RECT rect{};
        if(GetClientRect(hwnd,&rect))film.draw(rect.right,rect.bottom);
    }
    if(!out)return;
    auto now=Clock::now();
    char path[512];
    static auto log=[&](){std::snprintf(path,sizeof path,"%s/frames.csv",out);return std::fopen(path,"w");}();
    ++frame;
    if(log){
        std::fprintf(log,"%d,%.5f,%d\n",frame,std::chrono::duration<double,std::milli>(now-last).count(),GetForegroundWindow()==hwnd);
        if(frame%128==0)std::fflush(log);
    }
    last=now;
    static int step=std::getenv("RSE_RECORD")?std::atoi(std::getenv("RSE_RECORD")):0;
    if(step>0 && frame%step==0 && frame/step<=24){
        wchar_t file[512];
        swprintf_s(file,L"%hs/%04d.png",out,frame);
        auto init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        rse::compare::capture(hwnd,file);
        if(SUCCEEDED(init))CoUninitialize();
    }
}