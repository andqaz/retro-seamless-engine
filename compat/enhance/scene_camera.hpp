/**
 * Снимок перспективной камеры MiniGL до перехода к двумерному интерфейсу.
 * Подходит для индексированной геометрии фиксированного конвейера WGL.
 * Не меняет матрицы следующего кадра и не переносит состояние между контекстами.
 */
#pragma once
#include "settings.hpp"
#include <gl/GL.h>
#include <cmath>
namespace rse::enhance {
/// Сохраняет первый полноэкранный перспективный проход с записью глубины.
struct SceneCamera {
    HGLRC owner{};
    GLfloat view[16]{},projection[16]{};
    GLint viewport[4]{};
    unsigned attempts{};
    bool presented{};
    void observe(){
        if(owner || presented || attempts>=12)return;
        ++attempts;
        if(settings().geometry<=0 || settings().light<=0 || !wglGetCurrentContext())return;
        GLboolean writes{};
        glGetBooleanv(GL_DEPTH_WRITEMASK,&writes);
        if(!writes || !glIsEnabled(GL_DEPTH_TEST))return;
        glGetFloatv(GL_PROJECTION_MATRIX,projection);
        if(projection[11]!=-1 || projection[15]!=0 || projection[14]>=0)return;
        glGetIntegerv(GL_VIEWPORT,viewport);
        if(viewport[0] || viewport[1] || viewport[2]<320 || viewport[3]<200)return;
        glGetFloatv(GL_MODELVIEW_MATRIX,view);
        for(auto x:view)if(!std::isfinite(x))return;
        if(view[15]!=1 || view[3]!=0 || view[7]!=0 || view[11]!=0)return;
        owner=wglGetCurrentContext();
    }
    /// Применяет эффект ровно один раз до вывода HUD, сохраняя текущие матрицы.
    void beforeHud(void(*draw)(HWND,bool)){
        if(!owner || presented || owner!=wglGetCurrentContext())return;
        auto window=WindowFromDC(wglGetCurrentDC());
        RECT rect{};
        if(!GetClientRect(window,&rect) || viewport[2]!=rect.right || viewport[3]!=rect.bottom)return;
        GLint mode{};
        glGetIntegerv(GL_MATRIX_MODE,&mode);
        if(mode!=GL_PROJECTION)return;
        GLfloat p[16]{},v[16]{};
        glGetFloatv(GL_PROJECTION_MATRIX,p);
        glGetFloatv(GL_MODELVIEW_MATRIX,v);
        glLoadMatrixf(projection);
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(view);
        draw(window,true);
        glLoadMatrixf(v);
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(p);
        presented=true;
    }
};
}
