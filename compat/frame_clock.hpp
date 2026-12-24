/**
 * Часы вывода для локальных Win32-драйверов RSE. Измеряют завершённые
 * кадры через QPC. Реальное время игры, музыки и ввода не подменяется.
 */
#pragma once
#define NOMINMAX
#include <windows.h>
#include <timeapi.h>
#pragma comment(lib,"winmm.lib")
#include <cstdio>
#include <cstdlib>
#include "frame_trace.hpp"

namespace rse {
/// Совмещает ожидание высокоточного таймера с короткой доводкой до срока.
class FrameClock {
    LARGE_INTEGER freq{};
    LONGLONG period{}, deadline{}, previous{};
    HANDLE timer{};
    bool fineTimer{};
    FrameTrace trace;
    HANDLE counter{};
    volatile LONG* presents{};
    static LONGLONG now() {
        LARGE_INTEGER n;
        QueryPerformanceCounter(&n);
        return n.QuadPart;
    }
public:
    /// Создаёт таймер при первом обращении вне DllMain.
    FrameClock() {
        QueryPerformanceFrequency(&freq);
        char enabled[2]{};
        if(GetEnvironmentVariableA("RSE_SHOW_FPS",enabled,2)==1 && enabled[0]=='1') {
            wchar_t name[64]{};
            swprintf_s(name,L"Local\\RSE.Present.%lu",GetCurrentProcessId());
            counter=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(LONG),name);
            if(counter)presents=static_cast<volatile LONG*>(MapViewOfFile(counter,FILE_MAP_WRITE,0,0,sizeof(LONG)));
        }
        char value[16]{};
        const auto size = GetEnvironmentVariableA("RSE_FPS", value, sizeof(value));
        const int fps = size && size < sizeof(value) ? std::atoi(value) : 0;
        if (fps >= 10 && fps <= 360) {
            // Старые движки сами вызывают Sleep(1) между двумя Present.
            // Точный таймер RSE сам по себе не уменьшает шаг этих ожиданий.
            fineTimer=timeBeginPeriod(1)==TIMERR_NOERROR;
            period = (freq.QuadPart + fps/2) / fps;
            timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                             TIMER_MODIFY_STATE | SYNCHRONIZE);
        }
    }
    FrameClock(const FrameClock &) = delete;
    FrameClock &operator=(const FrameClock &) = delete;
    ~FrameClock() {
        if(presents)UnmapViewOfFile(const_cast<LONG*>(presents));
        if(counter)CloseHandle(counter);
        if (timer) CloseHandle(timer);
        if(fineTimer)timeEndPeriod(1);
    }
    /// Начинает новую серию после возврата фокуса. Обычные задержки внутри игры остаются в CSV.
    void discontinuity() {
        previous=deadline=0;
        trace.publish();
    }
    /// Не накапливает пропущенные такты после остановки или смены сцены.
    void wait() {
        if (!period) return;
        auto t = now();
        if (!deadline || t >= deadline + period) deadline = t;
        while (t < deadline) {
            const auto us = (deadline - t) * 1000000 / freq.QuadPart;
            if (timer && us > 400) {
                LARGE_INTEGER due;
                due.QuadPart = -10 * (us - 250);
                if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
                {
                    if(WaitForSingleObject(timer,DWORD((us+999)/1000))==WAIT_FAILED) {
                        CloseHandle(timer);
                        timer=nullptr;
                    }
                }
                else Sleep(1);
            } else if (us > 2000) Sleep(1);
            else YieldProcessor();
            t = now();
        }
        // После опоздания сдвигаем сетку, чтобы не выдавать пару кадров
        // практически без паузы. Малый джиттер остаётся в пределах одного такта.
        const auto late=t-deadline;
        const auto correction=period/16;
        deadline=t+period-(late<correction?late:correction);
    }
    /// Записывает интервал между успешными вызовами вывода.
    void finish() {
        if(presents)InterlockedIncrement(presents);
        if(!trace.active()) return;
        const auto t=now();
        if(previous) trace.append((t-previous)*1000.0/freq.QuadPart);
        previous = t;
    }
};
inline FrameClock &clock() {
    static FrameClock instance;
    return instance;
}
/// Записывает фактические параметры поверхности при создании устройства.
inline void mode(const char *api, unsigned width, unsigned height, long status) {
    FILE *out{};
    if (!fopen_s(&out,"rse-mode.log","a")) {
        std::fprintf(out,"%s %u x %u hr=%08lx\n",api,width,height,status);
        std::fclose(out);
    }
}
/// Загружает системную DLL по абсолютному пути, исключая повторный вход в клиент.
inline HMODULE systemModule(const wchar_t *name) {
    wchar_t path[MAX_PATH]{};
    const auto n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n >= MAX_PATH || wcscat_s(path,L"\\") || wcscat_s(path,name)) return nullptr;
    return LoadLibraryW(path);
}
}
