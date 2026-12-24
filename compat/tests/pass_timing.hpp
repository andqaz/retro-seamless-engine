/**
 * Проверка повторных проходов D3D8 и D3D9Ex на штатном HAL.
 * Барьер чтения применяется только в тесте после серии, чтобы в измерение
 * входило завершение GPU-команд, а не только их постановка в очередь.
 */
#pragma once
#include <algorithm>
#include <array>
#include <cstdio>

namespace rse::test {
/// Измеряет 20 серий после прогрева. При ошибке рендера или чтения возвращает false.
template<typename Draw,typename Sync>
bool passTiming(const char* api,unsigned width,unsigned height,Draw draw,Sync sync) {
    constexpr int batch=32;
    std::array<double,20> times{};
    LARGE_INTEGER freq{},start{},end{};
    QueryPerformanceFrequency(&freq);
    for(int i=0;i<8;++i) if(!draw()) return false;
    if(!sync()) return false;
    for(double& ms:times) {
        QueryPerformanceCounter(&start);
        for(int i=0;i<batch;++i) if(!draw()) return false;
        if(!sync()) return false;
        QueryPerformanceCounter(&end);
        ms=1000.*double(end.QuadPart-start.QuadPart)/double(freq.QuadPart)/batch;
    }
    std::sort(times.begin(),times.end());
    std::printf("%s %u x %u batch mean p50=%.4f p95=%.4f ms/pass (32 draws + readback)\n",
                api,width,height,(times[9]+times[10])/2,times[18]);
    return true;
}
}
