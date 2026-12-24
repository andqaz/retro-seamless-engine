/**
 * MiniGL для Win32. Таблица экспортов передаёт вызовы системному OpenGL.
 * Пауза применяется только перед фактической сменой буфера окна.
 */
#include "frame_clock.hpp"
#include <gl/GL.h>
#include "filter.hpp"
#include <algorithm>
#include <cstring>
#include "enhance/gl.hpp"
#include "enhance/material_gl.hpp"
#include "enhance/map_gl.hpp"
#include "enhance/projected_shadow.hpp"

#include "enhance/scene_camera.hpp"
#ifdef RSE_FRAME_PROBE
#include "tests/compare_gl.hpp"
#endif
namespace {
thread_local rse::enhance::SceneCamera camera;
void render(HWND window,bool world) {
#ifdef RSE_FRAME_PROBE
    const bool sample=rse::compare::requested();
    HRESULT init=E_FAIL;
    if(sample) {
        init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        if(!rse::compare::capture(window,L"before.png")) rse::mode("Probe before",0,0,E_FAIL);
    }
#endif
    rse::enhance::processGL(window,world);
#ifdef RSE_FRAME_PROBE
    if(sample) {
        if(!rse::compare::capture(window,L"after.png")) rse::mode("Probe after",0,0,E_FAIL);
        if(SUCCEEDED(init)) CoUninitialize();
    }
#endif
}
}
#pragma comment(linker,"/export:glDrawElements=_drawIndexed@16")
/// Выделяет только явно помеченные проекции и передаёт остальные примитивы драйверу.
extern "C" void WINAPI drawIndexed(GLenum mode,GLsizei count,GLenum type,const void* indices) {
    if(mode==GL_TRIANGLES && count>=24)camera.observe();
    if(!rse::enhance::projectedShadow(mode,count,type,indices)) glDrawElements(mode,count,type,indices);
    else {
        static thread_local bool logged=false;
        if(!logged){rse::mode("SoftProjection",1,1,S_OK);logged=true;}
    }
}
namespace {
// AF применяется к поверхностям с цепочкой mip, без размытия текста и спрайтов.
int minFilter(GLenum target,GLenum key,int value) {
    if(target!=GL_TEXTURE_2D || key!=GL_TEXTURE_MIN_FILTER) return value;
    if(value!=GL_LINEAR_MIPMAP_NEAREST && value!=GL_LINEAR_MIPMAP_LINEAR) return value;
    if(rse::anisotropy()) {
        constexpr GLenum maxAnisotropy=0x84FF,textureAnisotropy=0x84FE;
        static thread_local HGLRC previous{};
        static thread_local GLfloat level{};
        auto context=wglGetCurrentContext();
        if(context!=previous) {
            previous=context;
            level=0;
            auto ext=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
            if(ext && std::strstr(ext,"GL_EXT_texture_filter_anisotropic")) {
                glGetFloatv(maxAnisotropy,&level);
                level=std::min(level,GLfloat(rse::anisotropy()));
            }
        }
        if(context && level>1) glTexParameterf(target,textureAnisotropy,level);
    }
    return rse::smoothMips()?GL_LINEAR_MIPMAP_LINEAR:value;
}
}
#pragma comment(linker,"/export:glTexParameterf=_parameterF@12")
#pragma comment(linker,"/export:glTexParameteri=_parameterI@12")
/// Передаёт вещественный параметр без округления, кроме перечисления MIN_FILTER.
extern "C" void WINAPI parameterF(GLenum target,GLenum key,GLfloat value) {
    if(key==GL_TEXTURE_MIN_FILTER && (value==GL_LINEAR_MIPMAP_NEAREST || value==GL_LINEAR_MIPMAP_LINEAR))
        value=GLfloat(minFilter(target,key,int(value)));
    glTexParameterf(target,key,value);
}
/// Применяет тот же профиль для целочисленного варианта OpenGL.
extern "C" void WINAPI parameterI(GLenum target,GLenum key,GLint value) {
    glTexParameteri(target,key,minFilter(target,key,value));
}
#pragma comment(linker,"/export:glOrtho=_ortho@48")
/// Сохраняет исходную пропорцию интерфейса при полноэкранной ортографической проекции.
extern "C" void WINAPI ortho(double left, double right, double bottom, double top, double nearZ, double farZ) {
    char option[8]{};
    rse::shadow::composite(rse::enhance::settings().split);
    if(left==0 && top==0 && right>0 && bottom>0)camera.beforeHud(render);
    if (left == 0 && top == 0 && right > 0 && bottom > 0 &&
        GetEnvironmentVariableA("RSE_HUD43",option,sizeof(option)) && option[0]=='1') {
        GLint viewport[4]{};
        glGetIntegerv(GL_VIEWPORT,viewport);
        if (viewport[2] == right && viewport[3] == bottom && 3*right > 4*bottom) {
            const double padding = right * (right * 0.75 / bottom - 1) / 2;
            left -= padding;
            right += padding;
        }
    }
    glOrtho(left,right,bottom,top,nearZ,farZ);
}
// Каждая функция OpenGL сохраняет ABI Win32, включая размер стека и тип результата.
// Импорт wglGetCurrentContext заставляет загрузчик связать системный модуль до DllMain.
static FARPROC functions[400];
#define RSE_GL(name,index) \
    __pragma(comment(linker,"/export:" #name "=_forward_" #name)) \
    extern "C" __declspec(naked) void forward_##name() { __asm jmp dword ptr [functions + index * 4] }
#include "rsegl.inc"
#undef RSE_GL

/// Связывает экспортированные функции с уже загруженным OpenGL без запуска контекста.
BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    HMODULE api = GetModuleHandleW(L"opengl32.dll");
    if (!api) return FALSE;
#define RSE_GL(name,index) functions[index] = GetProcAddress(api, #name); if (!functions[index]) return FALSE;
#include "rsegl.inc"
#undef RSE_GL
#define RSE_GL(name,index) if(strcmp(#name,"glTexImage2D")==0)functions[index]=reinterpret_cast<FARPROC>(rse::maps::upload);
#include "rsegl.inc"
#undef RSE_GL
    // MiniGL-клиенты выбирают формат через WGL. Системная привязка окна
    // к ICD выполняется GDI, включая запуск аппаратного драйвера.
    HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
#define RSE_GL(name,index) if (strcmp(#name,"wglChoosePixelFormat")==0 || strcmp(#name,"wglSetPixelFormat")==0 || strcmp(#name,"wglGetPixelFormat")==0 || strcmp(#name,"wglDescribePixelFormat")==0) functions[index]=GetProcAddress(gdi,#name+3);
#include "rsegl.inc"
#undef RSE_GL
    return TRUE;
}
#pragma comment(linker,"/export:wglSwapBuffers=_swap@4")
/// Выводит кадр текущего контекста и сохраняет результат GDI.
extern "C" BOOL WINAPI swap(HDC dc) {
    if (!wglGetCurrentContext()) return FALSE;
    rse::shadow::composite(rse::enhance::settings().split);
    static HWND last{};
    HWND window = WindowFromDC(dc);
    if (window && window != last) {
        RECT rect{};
        GetClientRect(window, &rect);
        if(GetEnvironmentVariableA("RSE_VIEW_WIDTH",nullptr,0) && rect.right>0 && rect.bottom>0 &&
           rect.right<=GetSystemMetrics(SM_CXSCREEN) && rect.bottom<=GetSystemMetrics(SM_CYSCREEN) &&
           (GetWindowLongW(window,GWL_STYLE)&WS_CAPTION)) {
            SetWindowLongW(window,GWL_STYLE,WS_POPUP|WS_VISIBLE);
            SetWindowPos(window,HWND_TOP,(GetSystemMetrics(SM_CXSCREEN)-rect.right)/2,
                (GetSystemMetrics(SM_CYSCREEN)-rect.bottom)/2,rect.right,rect.bottom,SWP_FRAMECHANGED);
        }
        rse::mode("WGL",rect.right,rect.bottom,0);
        last = window;
    }
    if(!camera.presented)render(window,false);
    if(rse::enhance::textureCache()){
        const auto before=rse::material::neuralCount();
        rse::material::process();
        const auto after=rse::material::neuralCount();
        if(after && (!before || after/64!=before/64))
            rse::mode("World2x",after,rse::material::networkSize(),S_OK);
    }
    camera={};
    rse::clock().wait();
    const auto ok = SwapBuffers(dc);
    if (ok) rse::clock().finish();
    return ok;
}

