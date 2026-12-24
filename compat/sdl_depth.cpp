/**
 * Предварительный проход освещения OpenGL Core через SDL DynAPI.
 * Работает только с ABI комплектных SDL2 Ironwail и SDL3 Yamagi.
 * При неизвестной версии возвращает SDL штатный набор функций.
 */
#include <windows.h>
#include <gl/GL.h>
#include <cstdio>
#include <cstring>
#include "enhance/core_depth.hpp"
#include "enhance/map_gl.hpp"
#include "enhance/scale4_core.hpp"
// Индексы SDL_GL_GetProcAddress и SDL_GL_SwapWindow получены из
// SDL_dynapi_procs.h для Windows, SDL 2.30.9 и 3.4.12 соответственно.
#ifdef RSE_FRAME_PROBE
#include "tests/compare_gl.hpp"
#include "frame_trace.hpp"
#include <chrono>
#endif
#ifdef _WIN64
using Result=void;
constexpr unsigned version=1,getSlot=514,slot=526,entries=844;
constexpr auto library=L"SDL2.dll";
#else
using Result=bool;
constexpr unsigned version=2,getSlot=195,slot=202,entries=1270;
constexpr auto library=L"SDL3.dll";
#endif
namespace {
Result (__cdecl *present)(void*);
thread_local GLuint scene{};
thread_local GLint maxSamples=-1;
FARPROC (__cdecl *lookup)(const char*);
void (WINAPI *bindFramebuffer)(GLenum,GLuint);
void WINAPI bind(GLenum target,GLuint fb) {
    // Сцена с MSAA предшествует интерфейсу. Временные проходы с той же
    // глубиной не должны заменять выбранный буфер меньшим разрешением.
    if(target!=rse::surface::readTarget && !fb && maxSamples<0){
        GLint current{};
        glGetIntegerv(0x8CA6,&current);
        scene=current;
    }
    bindFramebuffer(target,fb);
    if(fb && target!=rse::surface::readTarget){
        GLint samples{};
        glGetIntegerv(0x80A9,&samples);
        if(samples>maxSamples){
            maxSamples=samples;
            scene=fb;
        }
    }
}
#ifdef _WIN64
// Ironwail загружает текстуры напрямую. Обрабатываем связанную карту
// перед выдачей bindless-дескриптора, пока доступна вся цепочка mip.
using Handle=unsigned long long;
Handle (WINAPI *getHandle)(GLuint);
Handle (WINAPI *getSampler)(GLuint,GLuint);
void prepareBound(GLuint texture){
    constexpr GLenum target=GL_TEXTURE_2D;
    GLint bound{};
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
    if(!texture || GLuint(bound)!=texture)return;
    if(rse::enhance::textureCache()){
        GLint w{},h{},format{},state{};
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_WIDTH,&w);
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_HEIGHT,&h);
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
        bool safe=w>=32 && h>=32 && w<=512 && h<=512 && !(w%4) && !(h%4) &&
                  (format==GL_RGBA8 || format==GL_RGB8 || format==GL_RGBA || format==GL_RGB);
        for(GLenum key:{0x88ED,0x88EF,GL_PACK_ROW_LENGTH,GL_UNPACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,
                        GL_UNPACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS,GL_UNPACK_SKIP_PIXELS}){
            if(!safe)break;
            glGetIntegerv(key,&state);
            safe=state==0;
        }
        if(safe)try{
            // Повторный запрос дескриптора с другим сэмплером не должен
            // повторно усиливать тот же рельеф. Кеш привязан к GL-контексту.
            struct Stamp { HGLRC context; GLuint texture; unsigned hash; };
            static thread_local Stamp stamps[4096]{};
            auto& stamp=stamps[texture%4096];
            auto hash=[](const rse::maps::Image& image){
                unsigned value=0;
                for(auto pixel:image)value=value*16777619u+pixel;
                return value;
            };
            rse::maps::Image pixels(w*h);
            auto context=wglGetCurrentContext();
            bool enlarged=false;
            for(int l=0;l<6;++l){
                GLint width{},height{};
                glGetTexLevelParameteriv(target,l,GL_TEXTURE_WIDTH,&width);
                glGetTexLevelParameteriv(target,l,GL_TEXTURE_HEIGHT,&height);
                if(width<16 || height<16 || width>w || height>h || width%2)break;
                pixels.resize(width*height);
                glGetTexImage(target,l,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                if(!l && stamp.context==context && stamp.texture==texture && stamp.hash==hash(pixels))return;
                if(!l && !enlarged && w<=256 && h<=256){
                    GLint mip{};
                    glGetTexLevelParameteriv(target,1,GL_TEXTURE_WIDTH,&mip);
                    auto generate=reinterpret_cast<rse::scale4::Generate>(wglGetProcAddress("glGenerateMipmap"));
                    if(mip==w/2 && generate && rse::scale4::enlargeBound()){
                        enlarged=true;
                        generate(target);
                        w*=4;h*=4;
                        --l;
                        continue;
                    }
                }
                rse::maps::bake(pixels,width,height);
                glTexSubImage2D(target,l,0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
                if(!l)stamp={context,texture,hash(pixels)};
            }
            static thread_local unsigned count{};
            ++count;
            if((count&(count-1))==0)rse::mode("MapMip",count,w,S_OK);
        }catch(const std::bad_alloc&){rse::mode("MapMip",w,h,E_OUTOFMEMORY);}
    }
}
Handle WINAPI materialHandle(GLuint texture){
    prepareBound(texture);
    return getHandle(texture);
}
Handle WINAPI materialSampler(GLuint texture,GLuint sampler){
    prepareBound(texture);
    return getSampler(texture,sampler);
}
#endif
rse::scale4::Generate generateMip{};
void WINAPI generateMaterial(GLenum target){
    if(target==GL_TEXTURE_2D)rse::scale4::enlargeBound();
    generateMip(target);
}
FARPROC __cdecl lookupGL(const char* name) {
    auto fn=lookup(name);
    if(version==2 && fn && name && !strcmp(name,"glGenerateMipmap")){
        generateMip=reinterpret_cast<rse::scale4::Generate>(fn);
        return reinterpret_cast<FARPROC>(generateMaterial);
    }
#ifdef _WIN64
    if(fn && name && !strcmp(name,"glGetTextureHandleARB")){
        getHandle=reinterpret_cast<decltype(getHandle)>(fn);
        return reinterpret_cast<FARPROC>(materialHandle);
    }
    if(fn && name && !strcmp(name,"glGetTextureSamplerHandleARB")){
        getSampler=reinterpret_cast<decltype(getSampler)>(fn);
        return reinterpret_cast<FARPROC>(materialSampler);
    }
#endif
    if(fn && name && !strcmp(name,"glTexImage2D"))return reinterpret_cast<FARPROC>(rse::maps::upload);
    if(version==1 && fn && name && !strcmp(name,"glBindFramebuffer")){
        bindFramebuffer=reinterpret_cast<decltype(bindFramebuffer)>(fn);
        return reinterpret_cast<FARPROC>(bind);
    }
    return fn;
}
Result __cdecl draw(void* window) {
    static thread_local rse::coregl::Pass pass;
    RECT rect{};
    auto hwnd=WindowFromDC(wglGetCurrentDC());
#ifdef RSE_FRAME_PROBE
    // Интервалы обмена буферов записываются только в диагностической сборке.
    using Clock=std::chrono::steady_clock;
    static thread_local rse::FrameTrace trace;
    static thread_local auto previous=Clock::now();
    auto now=Clock::now();
    trace.append(std::chrono::duration<double,std::milli>(now-previous).count());
    previous=now;
    const bool probe=rse::compare::requested();
    HRESULT init=probe?CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED):E_FAIL;
    if(probe)rse::compare::capture(hwnd,L"before.png");
#endif
    if(hwnd && GetClientRect(hwnd,&rect) && rse::enhance::depthLightingEnabled()){
#ifdef _WIN64
        if(scene)pass.draw(scene,true,rect.right,rect.bottom);
#else
        pass.draw(0,false,rect.right,rect.bottom);
#endif
    }
#ifdef RSE_FRAME_PROBE
    if(probe)rse::compare::capture(hwnd,L"after.png");
    if(SUCCEEDED(init))CoUninitialize();
#endif
    scene=0;
    maxSamples=-1;
    return present(window);
}
}
/// Заполняет таблицу через поставляемую игрой SDL, сохраняя остальные функции.
extern "C" __declspec(dllexport) int __cdecl SDL_DYNAPI_entry(unsigned v,void* table,unsigned bytes) {
    auto module=GetModuleHandleW(library);
    if(!module)return -1;
    auto entry=reinterpret_cast<decltype(&SDL_DYNAPI_entry)>(GetProcAddress(module,"SDL_DYNAPI_entry"));
    if(!entry || entry(v,table,bytes)<0)return -1;
    auto api=static_cast<FARPROC*>(table);
    if(v==version && bytes==entries*sizeof(FARPROC)){
        lookup=reinterpret_cast<decltype(lookup)>(api[getSlot]);
        api[getSlot]=reinterpret_cast<FARPROC>(lookupGL);
        present=reinterpret_cast<decltype(present)>(api[slot]);
        api[slot]=reinterpret_cast<FARPROC>(draw);
    }
    return 0;
}
