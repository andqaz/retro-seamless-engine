/**
 * Вывод RSE Enhance в текущем совместимом WGL-контексте.
 * Цвет копируется в локальную текстуру GPU, состояние игры восстанавливается
 * до SwapBuffers. Объекты принадлежат контексту и удаляются вместе с ним.
 */
#pragma once
#include "settings.hpp"
#include "gl_surface.hpp"
#include "light_map.hpp"
#include "runtime.hpp"
#include "shader.hpp"
#include <gl/GL.h>
#include <algorithm>
#include <cstdint>
#include <utility>
#include <cstdio>
#include <cstring>

namespace rse::enhance {
namespace gl {
template<typename T> T proc(const char* name) {
    auto address=wglGetProcAddress(name);
    return uintptr_t(address)<=3 || uintptr_t(address)==UINTPTR_MAX?nullptr:reinterpret_cast<T>(address);
}

/// Две опоры, высота пола и наклон проекции в координатах уровня.
struct Support {
    float x,y,u,v,z;
    float height{};
    struct Band {float x,y,h,width;};
    Band bands[4]{};
    struct Ray {float x,y,weight,r,g,b;} rays[3]{};
};
/// Данные карты освещения принадлежат адаптеру уровня.
struct RoomTexture {
    GLuint id{};
    float x{},y{},z{},sx{},sy{},sz{};
    const Support* supports{};
    int count{};
};
struct Pass {
    LightMap lightMap{};
    bool mapped{};
    HGLRC owner{};
    GLuint program{},image{},depth{},prior{},priorZ{};
    void (WINAPI *generate)(GLenum){};
    bool environment{};
    int priorWidth{},priorHeight{},priorZW{},priorZH{};
    ULONGLONG lastFrame{};
    bool temporalReady{},previousDepth{},reportedHistory{};
    GLuint contacts{};
    int contactWidth{},contactHeight{};
    int depthWidth{},depthHeight{};
    void (WINAPI *integer)(GLint,GLint){};
    int width{},height{};
    void (WINAPI *use)(GLuint){};
    void (WINAPI *active)(GLenum){};
    GLint (WINAPI *location)(GLuint,const char*){};
    void (WINAPI *uniform)(GLint,float,float,float,float){};

    bool init(bool allowPyramid=true) {
        use=proc<decltype(use)>("glUseProgram");
        active=proc<decltype(active)>("glActiveTexture");
        location=proc<decltype(location)>("glGetUniformLocation");
        integer=proc<decltype(integer)>("glUniform1i");
        uniform=proc<decltype(uniform)>("glUniform4f");
        auto create=proc<GLuint(WINAPI*)(GLenum)>("glCreateShader");
        auto source=proc<void(WINAPI*)(GLuint,GLsizei,const char*const*,const GLint*)>("glShaderSource");
        auto compile=proc<void(WINAPI*)(GLuint)>("glCompileShader");
        auto make=proc<GLuint(WINAPI*)()>("glCreateProgram");
        auto attach=proc<void(WINAPI*)(GLuint,GLuint)>("glAttachShader");
        auto link=proc<void(WINAPI*)(GLuint)>("glLinkProgram");
        auto discard=proc<void(WINAPI*)(GLuint)>("glDeleteShader");
        auto query=proc<void(WINAPI*)(GLuint,GLenum,GLint*)>("glGetProgramiv");
        if(!integer||!use||!active||!location||!uniform||!create||!source||!compile||!make||!attach||!link||!discard||!query)
            return false;
        const char* vertex="#version 120\nvoid main(){gl_Position=gl_Vertex;gl_TexCoord[0]=gl_MultiTexCoord0;}";
        generate=allowPyramid?proc<decltype(generate)>("glGenerateMipmap"):nullptr;
        const char* extensions=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
        // Старые приложения могут видеть сокращённый список расширений.
        const auto version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const bool coreLod=generate && version && version[0]>='3';
        if(!coreLod && (!extensions || !std::strstr(extensions,"GL_ARB_shader_texture_lod")))generate=nullptr;
        const char* fragment[]={
            coreLod?"#version 130\n":"#version 120\n",
            coreLod?"#define RSE_LIGHT_MAP\n#define RSE_PYRAMID\nuniform vec4 options;\n#define pyramidAt(p,l) textureLod(frame,p,l)\n":
            generate?"#extension GL_ARB_shader_texture_lod : enable\n#define RSE_PYRAMID\nuniform vec4 options;\n#define pyramidAt(p,l) texture2DLod(frame,p,l)\n":"",
            "#define RSE_DEPTH\n#define RSE_RECONSTRUCTION\nuniform int reconstruction;uniform sampler2D priorDepth,priorFrame;\n#define historyAt(p) texture2D(priorFrame,p)\nuniform sampler2D frame;uniform vec4 scale,amount,finishing;\n#define sampleAt(p) texture2D(frame,p)\n",
            kernel,depthLightingEnabled()?"void main(){gl_FragColor=depthLighting(gl_TexCoord[0].xy);}":"void main(){if(contactStage==1) gl_FragColor=contactField(gl_TexCoord[0].xy,scale.xy); else gl_FragColor=enhance(gl_TexCoord[0].xy,scale.xy,amount.xyz,vec3(amount.w,scale.zw),finishing);}"};
        auto vs=create(0x8B31), ps=create(0x8B30);
        source(vs,1,&vertex,nullptr);
        source(ps,5,fragment,nullptr);
        compile(vs);
        compile(ps);
        program=make();
        attach(program,vs);
        attach(program,ps);
        link(program);
        discard(vs);
        discard(ps);
        GLint linked{};
        query(program,0x8B82,&linked);
        if(!linked) {
            auto release=proc<void(WINAPI*)(GLuint)>("glDeleteProgram");
            if(release)release(program);
            program=0;
            // Некоторые драйверы публикуют LOD, но не линкуют его в compatibility-контексте.
            return generate && init(false);
        }
        glGenTextures(1,&image);
        return image!=0;
    }

    GLuint depthTarget{};
    surface::Functions resolveApi{};

    /// Переносит D24 из MSAA в обычную текстуру, не меняя цвет и сглаживание сцены.
    bool resolveDepth(int w,int h) {
        using namespace surface;
        if(!depthTarget) {
            if(!resolveApi.load())return false;
            resolveApi.gen(1,&depthTarget);
            if(!depthTarget)return false;
        }
        State guard(resolveApi);
        resolveApi.bind(drawTarget,depthTarget);
        glDrawBuffer(GL_NONE);
        if(depthWidth!=w || depthHeight!=h)
            glTexImage2D(GL_TEXTURE_2D,0,0x81A6,w,h,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
        resolveApi.attach(drawTarget,surface::depth,GL_TEXTURE_2D,depth,0);
        if(resolveApi.status(drawTarget)!=ready)return false;
        resolveApi.blit(0,0,w,h,0,0,w,h,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
        depthWidth=w;
        depthHeight=h;
        return true;
    }

    /// Копирует глубину из текущего источника без чтения данных на CPU.
    bool copyDepth(int w,int h) {
        GLint bits{},samples{};
        glGetIntegerv(GL_DEPTH_BITS,&bits);
        glGetIntegerv(0x80A9,&samples);
        if(!bits || (samples>1 && bits!=24))return false;
        if(!depth) {
            glGenTextures(1,&depth);
            if(!depth) return false;
        }
        active(0x84C1);
        glBindTexture(GL_TEXTURE_2D,depth);
        if(depthWidth!=w || depthHeight!=h) {
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
        }
        if(samples>1) {
            const bool resolved=resolveDepth(w,h);
            active(0x84C0);
            return resolved;
        }
        if(depthWidth!=w || depthHeight!=h) {
            glCopyTexImage2D(GL_TEXTURE_2D,0,0x81A6,0,0,w,h,0);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&depthWidth);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&depthHeight);
        } else glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
        active(0x84C0);
        return depthWidth==w && depthHeight==h;
    }

    static void quad() {
        glBegin(GL_TRIANGLE_STRIP);
        glTexCoord2f(0,0); glVertex2f(-1,-1);
        glTexCoord2f(1,0); glVertex2f(1,-1);
        glTexCoord2f(0,1); glVertex2f(-1,1);
        glTexCoord2f(1,1); glVertex2f(1,1);
        glEnd();
    }

    /// Обрабатывает кадр. Проекции движка исключают вторую направленную
    /// тень из глубины камеры, сохраняя ненаправленный контакт с поверхностью.
    bool draw(int w,int h,Settings profile,bool currentTarget=false,GLuint casters=0,bool engineShadows=false,RoomTexture room={}) {
        if(owner!=wglGetCurrentContext()) {
            *this={};
            owner=wglGetCurrentContext();
            if(!init()) { program=0; return false; }
        }
        if(!program || !image || w<1 || h<1) return false;
        const auto now=GetTickCount64();
        if(profile.reconstruction==2 && !prior) glGenTextures(1,&prior);
        const bool temporal=profile.reconstruction==2 && prior;
        const bool reuse=temporal && width==w && height==h && lastFrame && now-lastFrame<=100;
        if(temporal) {
            std::swap(image,prior);
            std::swap(width,priorWidth);
            std::swap(height,priorHeight);
            std::swap(depth,priorZ);
            std::swap(depthWidth,priorZW);
            std::swap(depthHeight,priorZH);
        }
        lastFrame=temporal?now:0;
        temporalReady=false;
        GLint oldProgram{},unit{};
        glGetIntegerv(0x8B8D,&oldProgram);
        glGetIntegerv(0x84E0,&unit);
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        active(0x84C0);
        if(!currentTarget) {
            glReadBuffer(GL_BACK);
            glDrawBuffer(GL_BACK);
        }
        glBindTexture(GL_TEXTURE_2D,image);
        if(width!=w || height!=h) {
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,0,0,w,h,0);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
        } else glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
        const bool valid=width==w && height==h;
        if(valid) {
            const float lod=environmentLod(w,h,profile.light,profile.surface,profile.glow,profile.atmosphere,profile.reconstruction);
            environment=generate && lod>0;
            if(generate) {
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,environment?GL_LINEAR_MIPMAP_LINEAR:GL_NEAREST);
                if(environment) {
                    glTexParameteri(GL_TEXTURE_2D,0x813D,7); // GL_TEXTURE_MAX_LEVEL
                    generate(GL_TEXTURE_2D);
                }
            }
            for(auto state:{GL_BLEND,GL_DEPTH_TEST,GL_ALPHA_TEST,GL_STENCIL_TEST,GL_CULL_FACE,
                            GL_SCISSOR_TEST,GL_COLOR_LOGIC_OP,GL_POLYGON_STIPPLE}) glDisable(state);
            glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            glViewport(0,0,w,h);
            const bool hasDepth=profile.geometry>0 && copyDepth(w,h);
            mapped=!engineShadows && currentTarget && environment && hasDepth && profile.light>0 &&
                   location(program,"lightMap")>=0 && lightMap.update(depth,w,h,casters);
            if(mapped){
                active(0x84C5);
                glBindTexture(GL_TEXTURE_2D,lightMap.texture);
                active(0x84C0);
            }
            temporalReady=reuse && hasDepth==previousDepth;
            previousDepth=hasDepth;
            if(temporalReady) {
                active(0x84C2);
                glBindTexture(GL_TEXTURE_2D,prior);
                active(0x84C3);
                glBindTexture(GL_TEXTURE_2D,hasDepth?priorZ:prior);
                active(0x84C0);
            }
            use(program);
            if(mapped)lightMap.direction(program);
            integer(location(program,"roomLight"),6);
            if(room.id){
                room.count=room.supports?std::clamp(room.count,0,8):0;
                integer(location(program,"supportCount"),room.count);
                if(room.count){
                    const auto upload=proc<void(WINAPI*)(GLint,GLsizei,const GLfloat*)>("glUniform4fv");
                    if(upload){
                        GLfloat data[88][4]{};
                        for(int i=0;i<room.count;++i){
                            const auto& a=room.supports[i];
                            auto f=data[11*i];
                            f[0]=a.x;f[1]=a.y;f[2]=a.u;f[3]=a.v;
                            for(int j=0;j<3;++j){
                                auto g=data[11*i+1+2*j],c=data[11*i+2+2*j];
                                auto ray=a.rays[j];
                                g[0]=a.z;g[1]=ray.x;g[2]=ray.y;g[3]=ray.weight;
                                c[0]=ray.r;c[1]=ray.g;c[2]=ray.b;c[3]=a.height;
                            }
                            for(int j=0;j<4;++j){
                                auto band=a.bands[j];
                                auto dest=data[11*i+7+j];
                                dest[0]=band.x;dest[1]=band.y;dest[2]=band.h;dest[3]=band.width;
                            }
                        }
                        upload(location(program,"supports[0]"),11*room.count,data[0]);
                    }
                }
                active(0x84C6);
                glBindTexture(0x806F,room.id);
                active(0x84C0);
                uniform(location(program,"roomOrigin"),room.x,room.y,room.z,0);
            }
            uniform(location(program,"roomScale"),room.sx,room.sy,room.sz,room.id?1.f:0.f);
            integer(location(program,"lightMap"),5);
            integer(location(program,"hasLightMap"),mapped?1:0);
            integer(location(program,"anchoredLight"),mapped || engineShadows);
            static const bool debugZ=GetEnvironmentVariableA("RSE_DEPTH_VIEW",nullptr,0)>0;
            if(generate)uniform(location(program,"options"),0.f,environment?lod:0.f,0.f,debugZ?1.f:0.f);
            integer(location(program,"priorFrame"),2);
            integer(location(program,"priorDepth"),3);
            integer(location(program,"reconstruction"),temporalReady?2:profile.reconstruction==2?4:profile.reconstruction==3?3:profile.reconstruction==1?1:0);
            integer(location(program,"sceneDepth"),1);
            integer(location(program,"haveDepth"),hasDepth?1:0);
            uniform(location(program,"scale"),1.f/w,1.f/h,profile.light,profile.split?1.f:0.f);
            uniform(location(program,"finishing"),profile.surface,profile.glow,profile.atmosphere,profile.geometry);
            uniform(location(program,"amount"),profile.detail,profile.color,profile.edges,profile.recovery);
            integer(location(program,"contactMap"),4);
            int stage=0;
            if((profile.reconstruction || profile.atmosphere>0) && hasDepth && w>=4 && h>=4) {
                if(!contacts) glGenTextures(1,&contacts);
                if(contacts) {
                    const int halfW=(w+1)/2,halfH=(h+1)/2;
                    active(0x84C4);
                    glBindTexture(GL_TEXTURE_2D,contacts);
                    const bool resized=contactWidth!=halfW || contactHeight!=halfH;
                    if(resized) {
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
                    }
                    // Исходный цвет уже скопирован. Временная область будет
                    // полностью перерисована итоговым проходом до SwapBuffers.
                    glViewport(0,0,halfW,halfH);
                    integer(location(program,"contactStage"),1);
                    quad();
                    if(resized) {
                        glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,0,0,halfW,halfH,0);
                        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&contactWidth);
                        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&contactHeight);
                    } else glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,halfW,halfH);
                    if(contactWidth==halfW && contactHeight==halfH) stage=2;
                    active(0x84C0);
                    glViewport(0,0,w,h);
                }
            }
            integer(location(program,"contactStage"),stage);
            quad();
            use(oldProgram);
        }
        if(!valid) lastFrame=0;
        glPopAttrib();
        active(unit);
        return valid;
    }
};
}
/// Обрабатывает текущий обратный буфер, не меняя окно и игровую проекцию.
inline void processGL(HWND window,bool world=false) {
    if(!settings().active()) return;
    static thread_local gl::Pass pass;
    RECT area{};
    if(GetClientRect(window,&area)) {
        bool focused=GetForegroundWindow()==GetAncestor(window,GA_ROOT);
        if(!focused) pass.lastFrame=0;
        bool first=pass.owner!=wglGetCurrentContext();
        static const bool projections=GetEnvironmentVariableW(L"RSE_SOFT_SHADOWS",nullptr,0)>0;
        bool ok=pass.draw(area.right,area.bottom,settings(),world,0,projections);
        static thread_local HGLRC reported{};
        if(world && ok && pass.mapped && reported!=pass.owner){
            rse::mode("SceneShadowGL",pass.lightMap.extent,pass.lightMap.extent,S_OK);
            reported=pass.owner;
        }
        if(!focused) pass.lastFrame=0;
        if(first && ok && pass.environment) rse::mode("RuntimeGL",area.right,area.bottom,S_OK);
        if(first && settings().geometry>0) rse::mode("GeometryDepth",pass.depthWidth,pass.depthHeight,pass.depthWidth?S_OK:S_FALSE);
        if(first && pass.contactWidth && ok) rse::mode("ContactHalf",pass.contactWidth,pass.contactHeight,S_OK);
        if(first && settings().reconstruction) rse::mode(settings().reconstruction==3?"GridGL":"SpatialGL",area.right,area.bottom,ok?S_OK:E_FAIL);
        if(pass.temporalReady && !pass.reportedHistory && ok) {
            rse::mode("TemporalGL",area.right,area.bottom,S_OK);
            pass.reportedHistory=true;
        }
        if(first) rse::mode("EnhanceGL",area.right,area.bottom,ok?S_OK:E_FAIL);
    }
}
}
