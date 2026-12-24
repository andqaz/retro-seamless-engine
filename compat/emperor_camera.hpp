/**
 * Подключает графические компоненты Emperor Reborn к потоку вывода RSE.
 * Лаунчер проверяет версию игры до создания процесса. Запуск после первого
 * кадра исключает работу с камерой из DllMain и повторный старт при Reset.
 */
#pragma once
#include "../third_party/EmperorReborn/PickingTracer.hpp"
#include "../third_party/EmperorReborn/InGameHudFix.hpp"
#include "../third_party/EmperorReborn/MovieFix.hpp"

namespace rse {
/// Включает общий расчёт обзора и выбора мышью, а также раскладку панели Moro.
inline void startEmperorCamera(){
    static const bool started=[]{
        char value[2]{};
        if(GetEnvironmentVariableA("RSE_EMPEROR_CAMERA",value,2)!=1 || value[0]!='1')return false;
        initHudFix();
        initMovieFix(false);
        tracerNoteThread();
        startPickingTracer();
        return true;
    }();
    (void)started;
}
}
