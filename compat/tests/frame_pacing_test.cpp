/**
 * Замер общего ограничителя DirectDraw, Direct3D и OpenGL по QPC.
 * Проверяет восстановление после задержки без изменения игрового времени.
 */
#include "../frame_clock.hpp"

static double seconds() {
    LARGE_INTEGER value,hz;
    QueryPerformanceCounter(&value);
    QueryPerformanceFrequency(&hz);
    return double(value.QuadPart)/double(hz.QuadPart);
}

static bool measure(int limit) {
    char value[12]{};
    sprintf_s(value,"%d",limit);
    SetEnvironmentVariableA("RSE_FPS",value);
    rse::FrameClock clock;
    clock.wait();
    const auto start=seconds();
    for(int frame=0;frame<limit*2;++frame){
        Sleep(1);
        clock.wait();
        clock.finish();
    }
    const auto rate=2.0*limit/(seconds()-start);
    Sleep(100);
    clock.wait();
    const auto resume=seconds();
    clock.wait();
    const auto interval=seconds()-resume;
    printf("%d: %.2f FPS, after stall %.2f ms\n",limit,rate,interval*1000);
    return rate>limit*.95 && rate<limit*1.03 && interval>.85/limit;
}

int main(){
    SetEnvironmentVariableA("RSE_TRACE",nullptr);
    return measure(30) && measure(60) && measure(120)?0:1;
}
