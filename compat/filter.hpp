/**
 * Параметры фильтрации для локальных клиентов D3D и OpenGL.
 * Окружение читается один раз на процесс, без изменения драйвера Windows.
 */
#pragma once
#include <windows.h>
#include <cstdlib>

namespace rse {
/// Возвращает запрошенную степень AF или ноль для штатного режима.
inline unsigned anisotropy() {
    static const unsigned level=[] {
        char text[8]{};
        const auto count=GetEnvironmentVariableA("RSE_AF",text,sizeof(text));
        if(!count || count>=sizeof(text)) return 0u;
        char* end{};
        const auto n=std::strtoul(text,&end,10);
        return !*end && (n==2 || n==4 || n==8 || n==16)?unsigned(n):0u;
    }();
    return level;
}
/// Запрашивает линейную интерполяцию только между существующими mip-уровнями.
inline bool smoothMips() {
    static const bool enabled=[] {
        char flag[2]{};
        return GetEnvironmentVariableA("RSE_MIPS",flag,2)==1 && flag[0]=='1';
    }();
    return enabled;
}
}
