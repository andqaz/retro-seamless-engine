/**
 * Диагностика частоты отрисовки GoldSrc в тестовой сборке.
 * Накапливает время вызова и направление камеры без записи на диск
 * в горячем пути. Интервалы относятся к движку, не к сканированию экрана.
 */
#pragma once
#include <array>
#include <cstdio>

namespace rse::trace {
struct Sample {
    LARGE_INTEGER tick;
    float x,y;
    unsigned textures;
    bool foreground;
};
inline std::array<Sample,16384> samples{};
inline unsigned used{};

/// Сохраняет направление взгляда из матрицы вида для отделения движения от загрузки.
inline void frame(unsigned textures){
    if(used==samples.size())return;
    // Запрашиваем обычную активацию тестового окна один раз при старте.
    // Решение принимает Windows. После переключения пользователем фокус не возвращаем.
    if(!used){
        HWND window=WindowFromDC(wglGetCurrentDC());
        DWORD owner{};
        if(window && GetWindowThreadProcessId(window,&owner) && owner==GetCurrentProcessId())
            SetForegroundWindow(window);
    }
    auto& sample=samples[used++];
    QueryPerformanceCounter(&sample.tick);
    GLfloat matrix[16]{};
    glGetFloatv(GL_MODELVIEW_MATRIX,matrix);
    sample.x=matrix[2];
    sample.y=matrix[6];
    sample.textures=textures;
    DWORD pid{};
    GetWindowThreadProcessId(GetForegroundWindow(),&pid);
    sample.foreground=pid==GetCurrentProcessId();
}

/// Записывает трассу в папку стенда при штатном выходе из тестового клиента.
inline void finish(){
    wchar_t path[MAX_PATH]{};
    const auto length=GetEnvironmentVariableW(L"RSE_BENCH_CSV",path,MAX_PATH);
    if(!used || !length || length>=MAX_PATH)return;
    FILE* out{};
    if(_wfopen_s(&out,path,L"wb"))return;
    LARGE_INTEGER rate{};
    QueryPerformanceFrequency(&rate);
    for(unsigned i=0;i<used;i++){
        const auto& s=samples[i];
        std::fprintf(out,"%.7f,%.6f,%.6f,%u,%d\n",double(s.tick.QuadPart)/double(rate.QuadPart),s.x,s.y,s.textures,int(s.foreground));
    }
    std::fclose(out);
    used=0;
}
}
