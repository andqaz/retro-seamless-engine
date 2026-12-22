/**
 * Мягкая граница проекционных теней MiniGL. Активируется только при явном
 * запросе приложения и специальном режиме смешивания материала проекции.
 * Не требует копирования буфера глубины на CPU или размытия готовой сцены.
 */
#pragma once
#include <windows.h>
#include <gl/GL.h>
#include <algorithm>
#include <cmath>
#include "projection_mask.hpp"

namespace rse::enhance {
/// Переносит помеченную проекцию в общую маску. На старых драйверах использует смещения.
/// Возвращает false, если нужно использовать исходный вызов OpenGL.
inline bool projectedShadow(GLenum mode,GLsizei count,GLenum type,const void* indices) {
    static const bool enabled=GetEnvironmentVariableW(L"RSE_SOFT_SHADOWS",nullptr,0)>0;
    if(!enabled || mode!=GL_TRIANGLES || !glIsEnabled(GL_POLYGON_OFFSET_FILL) ||
       !glIsEnabled(GL_BLEND)) return false;
    GLint src{},dst{},viewport[4]{};
    glGetIntegerv(GL_BLEND_SRC,&src);
    glGetIntegerv(GL_BLEND_DST,&dst);
    if(src!=GL_ZERO || dst!=GL_ONE_MINUS_SRC_COLOR) return false;
    struct Draw {GLenum mode;GLsizei count;GLenum type;const void* indices;};
    Draw call{mode,count,type,indices};
    if(rse::shadow::submit([](void* arg){
        auto& d=*static_cast<Draw*>(arg);
        glDrawElements(d.mode,d.count,d.type,d.indices);
    },&call))return true;
    using Blend=void(WINAPI*)(GLfloat,GLfloat,GLfloat,GLfloat);
    auto fn=wglGetProcAddress("glBlendColor");
    if(reinterpret_cast<uintptr_t>(fn)<=3 || uintptr_t(fn)==UINTPTR_MAX) return false;
    auto setColor=reinterpret_cast<Blend>(fn);
    glGetIntegerv(GL_VIEWPORT,viewport);
    const int radius=std::clamp((viewport[3]+540)/1080,1,3);
    constexpr GLenum constantColor=0x8001;
    glPushAttrib(GL_COLOR_BUFFER_BIT|GL_VIEWPORT_BIT);
    glBlendFunc(GL_ZERO,constantColor);
    // Радиально симметричный фильтр на 13 позициях. Сумма весов равна
    // 32. Складываем оптическую толщину, чтобы плотность внутри силуэта
    // не зависела от числа проходов. Состояние смешивания меняем лишь 4 раза.
    for(int weight:{8,3,2,1}) {
        const float w=weight/32.f;
        setColor(std::pow(.78f,w),std::pow(.79f,w),std::pow(.81f,w),1.f);
        for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) {
            const int d=x*x+y*y;
            if((d==0?8:d==1?3:d==2?2:d==4?1:0)!=weight) continue;
            glViewport(viewport[0]+radius*x,viewport[1]+radius*y,viewport[2],viewport[3]);
            glDrawElements(mode,count,type,indices);
        }
    }
    glPopAttrib();
    return true;
}
}
