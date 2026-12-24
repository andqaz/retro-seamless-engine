/**
 * Настройки обработки кадра. Значения передаются только дочерней игре
 * и считываются при первом выводе вне загрузчика DLL.
 */
#pragma once
#include <windows.h>
#include <cstdlib>

namespace rse::enhance {
/// Steam передаёт режим Studio через файл, остальные адаптеры через окружение.
inline bool texturesOnly=[]{
    char flag[4]{};
    return GetEnvironmentVariableA("RSE_TEXTURES_ONLY",flag,sizeof(flag))==1 && flag[0]=='1';
}();
/// Явный выбор опытной SurfaceNet для сравнительных запусков.
inline bool surfaceCNN(){
    static const bool enabled=[]{
        char value[8]{};
        return GetEnvironmentVariableA("RSE_SURFACE_CNN",value,sizeof(value))==1 && value[0]=='1';
    }();
    return enabled;
}

/// Отключает увеличение разрешения в контрольном процессе, сохраняя свет.
inline bool upscaleEnabled(){
    static const bool enabled=[]{
        char value[8]{};
        return GetEnvironmentVariableA("RSE_UPSCALE",value,sizeof(value))!=1 || value[0]!='0';
    }();
    return enabled;
}

/// Уровни в долях единицы. Нулевая сумма отключает все дополнительные проходы.
struct Settings {
    float detail{}, color{}, edges{};
    float recovery{}, light{};
    bool split{};
    float surface{},glow{},atmosphere{},geometry{};
    int reconstruction{};
    bool active() const { return reconstruction>0 || detail>0 || color>0 || edges>0 || recovery>0 || light>0 || surface>0 || glow>0 || atmosphere>0 || geometry>0; }
};

/// Разрешение на замену материалов передаётся отдельно от экранных фильтров.
inline bool textureCache(){
    static const bool enabled=[]{
        char value[8]{};
        return GetEnvironmentVariableA("RSE_TEXTURE_CACHE",value,sizeof(value))==1 && value[0]=='1';
    }();
    return enabled;
}
/// Отдельный проход по Z работает перед оконной сетью без повторной обработки цвета.
inline bool depthLightingEnabled() {
    static const bool enabled=[] {
        char value[2]{};
        return GetEnvironmentVariableA("RSE_DEPTH_LIGHT",value,2)==1 && value[0]=='1';
    }();
    return enabled;
}
/// Возвращает проверенный профиль текущего процесса, игнорируя ошибочные поля.
inline const Settings& settings() {
    auto amount=[](const char* key) {
        char text[8]{};
        auto n=GetEnvironmentVariableA(key,text,sizeof(text));
        if(!n || n>=sizeof(text)) return 0.f;
        char *end{};
        auto value=std::strtoul(text,&end,10);
        return !*end && value<=100 ? float(value)*.01f : 0.f;
    };
    static const Settings profile{amount("RSE_DETAIL"),amount("RSE_COLOR"),amount("RSE_EDGES"),
                                  amount("RSE_RECOVERY"),amount("RSE_LIGHT"),amount("RSE_SPLIT")>0,amount("RSE_SURFACE"),amount("RSE_GLOW"),amount("RSE_ATMOSPHERE"),amount("RSE_GEOMETRY"),int(amount("RSE_RECONSTRUCTION")*100.f+0.5f)};
    return profile;
}
}
