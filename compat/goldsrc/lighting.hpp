/**
 * Обработка сцены в текущем буфере GoldSrc до отрисовки интерфейса.
 * Читает профиль локального мода один раз, не зависит от фокуса окна и WGC.
 */
#pragma once
#include "../frame_clock.hpp"
#include "../enhance/gl.hpp"
#include "studio_light.hpp"
#include "actor_shadow.hpp"
#include "../enhance/projection_mask.hpp"
#include <fstream>
#include <filesystem>

namespace rse::studio {
/// Находит каталог активного мода по расположению адаптера.
inline std::filesystem::path modPath() {
    HMODULE mod{};
    wchar_t name[MAX_PATH]{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(&modPath),&mod))return {};
    auto count=GetModuleFileNameW(mod,name,MAX_PATH);
    if(!count || count>=MAX_PATH)return {};
    return std::filesystem::path(name).parent_path().parent_path();
}
/// Читает профиль из каталога, в котором находится активный клиент.
inline enhance::Settings readProfile() {
    auto dir=modPath();
    if(dir.empty())return {};
    std::ifstream stream(dir/L"cl_dlls/rse-light.ini");
    std::string magic;
    if(!(stream>>magic) || magic!="RSE1")return {};
    enhance::Settings s;
    for(auto value:{&s.detail,&s.color,&s.edges,&s.recovery,&s.light,&s.surface,&s.glow,&s.atmosphere,&s.geometry}) {
        int percent{};
        if(!(stream>>percent) || percent<0 || percent>100)return {};
        *value=percent*.01f;
    }
    if(!(stream>>s.reconstruction>>s.split) || s.reconstruction<0 || s.reconstruction>3)return {};
    int only{};
    enhance::texturesOnly=(stream>>only) && only==1;
    return s;
}

inline const enhance::Settings& profileSettings(){
    static const auto settings=readProfile();
    return settings;
}
/// Подготовка фиксированного конвейера для записи силуэтов в маску.
inline void projectionState(){
    const auto active=enhance::gl::proc<void(WINAPI*)(GLenum)>("glActiveTexture");
    const auto use=enhance::gl::proc<void(WINAPI*)(GLuint)>("glUseProgram");
    if(!active || !use)return;
    use(0);
    GLint units=1;
    glGetIntegerv(0x84E2,&units);
    for(int i=0;i<units;++i){active(surface::unit0+i);glDisable(GL_TEXTURE_2D);}
    for(GLenum flag:{GL_LIGHTING,GL_CULL_FACE,GL_BLEND,GL_ALPHA_TEST,GL_FOG,GL_STENCIL_TEST})
        glDisable(flag);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1,-1);
 }
/// Добавляет статичные проекции в маску движка после отрисовки непрозрачной сцены.
inline void floorShadows(const char* world){
    static const auto mod=modPath();
    const auto& profile=profileSettings();
    if(mod.empty() || profile.light<=0 || profile.geometry<=0)return;
    auto list=casters.get(world,mod);
    if(!list && std::none_of(casters.switched.begin(),casters.switched.end(),[](GLuint id){return id!=0;}))return;
    shadow::submit([](void* arg){
        projectionState();
        glColor4f(.93f,.93f,.93f,1);
        if(auto id=*static_cast<GLuint*>(arg))glCallList(id);
        for(size_t i=0;i<casters.switched.size();++i)
            if(casters.switched[i] && casters.room.groups[i].active)glCallList(casters.switched[i]);
    },&list);
}
inline thread_local std::vector<enhance::gl::Support> supports;
struct ModelProfile {bsp::Point base;PoseProfile profile;size_t slot;};
inline thread_local std::vector<ModelProfile> bodies;
/// Группирует точки опоры в две зоны по наиболее удалённым вершинам.
inline void supportPair(const ActorProjection& actor){
    const auto& points=actor.contacts;
    auto body=std::find_if(bodies.begin(),bodies.end(),[&](const ModelProfile& m){
        auto d=m.base-actor.floorOrigin;
        return dot(d,d)<.01f;
    });
    if(body==bodies.end()){
        if(bodies.size()>=128)return;
        bodies.push_back({actor.floorOrigin,actor.profile,SIZE_MAX});
        body=bodies.end()-1;
    }else body->profile.merge(actor.profile);
    if(body->slot!=SIZE_MAX || points.empty())return;
    auto farthest=[&](bsp::Point p){
        float d=-1;auto result=p;
        for(auto q:points)if(dot(q-p,q-p)>d){d=dot(q-p,q-p);result=q;}
        return result;
    };
    auto a=farthest(points.front()),b=farthest(a);
    auto left=a,right=b;
    int l=1,r=1;
    for(auto p:points){
        if(dot(p-a,p-a)<dot(p-b,p-b)){left=left+p;++l;}
        else{right=right+p;++r;}
    }
    left=left*(1.f/l);right=right*(1.f/r);
    enhance::gl::Support pair{left.x,left.y,right.x,right.y,a.z};
    for(size_t i=0;i<actor.rays.size();++i){
        auto ray=actor.rays[i];
        pair.rays[i]={ray.cast.x,ray.cast.y,ray.weight,ray.color.x,ray.color.y,ray.color.z};
    }
    const auto& bounce=actor.bounce;
    pair.rays[2]={bounce.direction.x,bounce.direction.y,bounce.intensity,bounce.color.x,bounce.color.y,bounce.color.z};
    body->slot=supports.size();
    supports.push_back(pair);
}
/// Один раз передаёт поле видимости уровня на GPU и восстанавливает состояние клиента.
inline enhance::gl::RoomTexture roomTexture(){
    auto& field=casters.room;
    auto& texture=casters.volume;
    if(!texture && !field.rgba.empty()){
        using Upload=void(WINAPI*)(GLenum,GLint,GLint,GLsizei,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
        auto upload=enhance::gl::proc<Upload>("glTexImage3D");
        if(!upload)return {};
        glPushAttrib(GL_TEXTURE_BIT);
        glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glGenTextures(1,&texture);
        constexpr GLenum target=0x806F;
        glBindTexture(target,texture);
        for(GLenum axis:{GL_TEXTURE_WRAP_S,GL_TEXTURE_WRAP_T,0x8072})glTexParameteri(target,axis,0x812F);
        glTexParameteri(target,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(target,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        upload(target,0,GL_RGBA8,field.nx,field.ny,field.nz,0,GL_RGBA,GL_UNSIGNED_BYTE,field.rgba.data());
        GLint width{};
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_WIDTH,&width);
        if(!width){glDeleteTextures(1,&texture);texture=0;}
        glPopClientAttrib();
        glPopAttrib();
        if(field.energyGrid.empty())field.rgba.clear();
        mode("RoomLights",unsigned(field.lights.size()),unsigned(field.nx*field.ny*field.nz),texture?S_OK:E_FAIL);
    }
    if(!texture)return {};
    if(field.firstDirty>=0){
        using Patch=void(WINAPI*)(GLenum,GLint,GLint,GLint,GLint,GLsizei,GLsizei,GLsizei,GLenum,GLenum,const void*);
        auto patch=enhance::gl::proc<Patch>("glTexSubImage3D");
        if(patch){
            glPushAttrib(GL_TEXTURE_BIT);
            glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
            glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
            glPixelStorei(GL_UNPACK_ALIGNMENT,1);
            glBindTexture(0x806F,texture);
            patch(0x806F,0,0,0,field.firstDirty,field.nx,field.ny,field.lastDirty-field.firstDirty+1,
                GL_RGBA,GL_UNSIGNED_BYTE,field.rgba.data()+4*field.firstDirty*field.nx*field.ny);
            glPopClientAttrib();
            glPopAttrib();
            if(field.changes<=8)mode("RoomSwitch",field.changes,unsigned(field.lastDirty-field.firstDirty+1),S_OK);
            field.firstDirty=field.lastDirty=-1;
        }
    }
    for(const auto& body:bodies){
        if(body.slot>=supports.size())continue;
        auto& support=supports[body.slot];
        support.height=body.profile.resolve(support.bands);
        for(auto& band:support.bands){
            band.x+=body.base.x-.5f*(support.x+support.u);
            band.y+=body.base.y-.5f*(support.y+support.v);
        }
    }
    // Ограничиваем число проверок на пиксель. Невидимые дальние модели,
    // вызванные движком раньше, не должны вытеснять ближайшие опоры.
    if(supports.size()>8){
        GLfloat view[16]{};
        glGetFloatv(GL_MODELVIEW_MATRIX,view);
        auto distance=[&](const enhance::gl::Support& a){
            float x=.5f*(a.x+a.u),y=.5f*(a.y+a.v);
            float d=-(view[2]*x+view[6]*y+view[10]*a.z+view[14]);
            float side=view[0]*x+view[4]*y+view[8]*a.z+view[12];
            return d*d+side*side+(d<0?1.e8f:0.f);
        };
        std::partial_sort(supports.begin(),supports.begin()+8,supports.end(),
            [&](const auto& a,const auto& b){return distance(a)<distance(b);});
        supports.resize(8);
    }
    auto p=field.origin;
    return {texture,p.x,p.y,p.z,1.f/(field.cell*field.nx),1.f/(field.cell*field.ny),1.f/(field.cell*field.nz),supports.data(),int(supports.size())};
}
/// Выполняет общий шейдер RSE на сцене в едином буфере чтения и записи.
inline void illuminate() {
    const auto& profile=profileSettings();
    if(!profile.active() || !wglGetCurrentContext())return;
    GLint rect[4]{},source{},target{};
    glGetIntegerv(GL_VIEWPORT,rect);
    glGetIntegerv(GL_READ_BUFFER,&source);
    glGetIntegerv(GL_DRAW_BUFFER,&target);
    if(rect[0] || rect[1] || rect[2]<320 || rect[3]<200 || source!=target || !target)return;
    static thread_local enhance::gl::Pass pass;
    const bool changed=pass.owner!=wglGetCurrentContext() || rect[2]!=pass.width || rect[3]!=pass.height;
    const bool ok=pass.draw(rect[2],rect[3],profile,true,0,true,roomTexture());
    static thread_local bool failed{};
    if(changed && (!failed || ok)) {
        mode("StudioGL",rect[2],rect[3],ok?S_OK:E_FAIL);
        if(ok && pass.environment)mode("StudioLight",rect[2],rect[3],S_OK);
        GLint bits{},samples{};
        glGetIntegerv(GL_DEPTH_BITS,&bits);
        glGetIntegerv(0x80A9,&samples);
        mode("StudioDepth",bits,samples,pass.depthWidth?S_OK:S_FALSE);
    }
    failed=!ok;
}
}
