/**
 * Клиент одиночного мода RSE. Реализует публичный ABI GoldSrc v1,
 * делегируя игровую логику локальной копии клиента игрока.
 * Рендер получает отдельную копию таблицы Studio, память движка не меняется.
 */
#define NOMINMAX
#include <windows.h>
#include "../enhance/projection_mask.hpp"
#include "../enhance/material_gl.hpp"
#include <string>
#include "lighting.hpp"
#include "brush_pass.hpp"
#include "arc_cache.hpp"
#ifdef RSE_FIXTURES
#include "fixtures.hpp"
#endif
#include "actor_shadow.hpp"
#include "studio_materials.hpp"
#ifdef RSE_SHELL
#include "shell_motion.hpp"
#endif
#ifdef RSE_ATLAS_TRACE
#include "../experiments/daylight/atlas_trace.hpp"
#endif

namespace {
using O=void*;
using Event=int(*)(O);
using Sound=void(*)(O,float);
using Draw=void(*)();
struct Studio {
    Draw preceding[5];
    struct Model {char name[64];};
    const Model* (*modelByIndex)(int);
    Draw untilBones[10];
    float**** (*bones)();
    Draw lightTransform,aliasTransform;
    float*** (*rotation)();
    void (*setup)(int,O*,O*);
    Draw untilHeader[14];
    void (*header)(O);
    Draw renderModel,setupRenderer;
    Draw restore;
    Draw chrome,hardware;
    Draw shadow;
    Draw remaining[4];
};
static_assert(sizeof(Studio)==46*4);
Studio studio{};
Draw originalShadow{};
void (*originalSetup)(int,O*,O*);
void (*originalHeader)(O);
thread_local rse::studio::ActorProjection actor;
thread_local std::vector<rse::studio::Point> silhouettes,contacts;

#ifdef RSE_SHELL
thread_local std::vector<unsigned char> flexModel;
#ifdef RSE_DIGITS
thread_local rse::studio::PoseCache poseCache;
thread_local auto* const poseCachePtr=&poseCache;
#else
constexpr rse::studio::PoseCache* poseCachePtr=nullptr;
#endif
thread_local bool pendingFlex{};
thread_local unsigned flexFrames{};
#endif
void header(O model){
#ifdef RSE_SHELL
    pendingFlex=model && studio.bones && !std::memcmp(static_cast<const unsigned char*>(model)+64,"RSEF",4);
#endif
    const auto& profile=rse::studio::profileSettings();
    rse::arc::current=nullptr;
    if(!profile.split && studio.bones)model=rse::arc::adapt(model,profile.geometry);
    actor.beginModel(static_cast<const unsigned char*>(model));
    originalHeader(model);
    rse::studio::registerMaterials(actor.header);
}
void setup(int body,O* group,O* part){
#ifdef RSE_SHELL
    if(pendingFlex){
        pendingFlex=false;
        try{
            auto bones=reinterpret_cast<const rse::studio::BoneMatrix*>(studio.bones());
            if(auto alternate=rse::studio::flexShell(actor.header,bones,flexModel,poseCachePtr)){
                ++flexFrames;
                originalHeader(alternate);
                actor.beginModel(alternate);
            }
        }catch(const std::bad_alloc&){
            rse::mode("ShellMemory",0,0,E_OUTOFMEMORY);
        }
    }
#endif
    originalSetup(body,group,part);
    actor.part=part?*part:nullptr;
    auto mesh=rse::arc::current;
    if(mesh && mesh->bytes()==actor.header && studio.bones)
        mesh->pose(actor.part,reinterpret_cast<const rse::arc::Matrix*>(studio.bones()));
}
HMODULE client() {
    static HMODULE instance=[]{
        wchar_t name[MAX_PATH]{};
        HMODULE mod{};
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&client),&mod))return HMODULE{};
        const auto n=GetModuleFileNameW(mod,name,MAX_PATH);
        if(!n || n>=MAX_PATH)return HMODULE{};
        std::wstring path(name);
        return LoadLibraryExW((std::filesystem::path(path).parent_path().parent_path().parent_path()/L"valve/cl_dlls/client.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    }();
    return instance;
}
template<class T> T callback(const char* name) {
    return client()?reinterpret_cast<T>(GetProcAddress(client(),name)):nullptr;
}
// Направление проекции определяется источниками текущей карты.
// За пределами валидной геометрии сохраняется стандартная тень игры.
void shadow() {
    using namespace rse::studio;
    static bool reported=false;
    if(actor.part && studio.bones && studio.rotation && profileSettings().light>0){
        auto bones=reinterpret_cast<const BoneMatrix*>(studio.bones());
        auto root=reinterpret_cast<const BoneMatrix*>(studio.rotation());
        try{
            bool conflict=false;
            if(root && actor.project(casters.room,bones,root->position(),conflict) &&
               silhouettes.size()+actor.indices.size()<=600000){
                supportPair(actor);
                if(contacts.size()<2048)contacts.insert(contacts.end(),actor.contacts.begin(),actor.contacts.end());
                for(auto index:actor.indices)silhouettes.push_back(actor.pose[index]);
                if(!reported)rse::mode("ActorLight",unsigned(actor.pose.size()),unsigned(actor.indices.size()/3),S_OK);
                reported=true;
                return;
            }
            // Проекция движка при пересечении опоры нарисует силуэт
            // поверх самой модели. Без подходящего пола пропускаем эту часть.
            if(conflict)return;
        }catch(const std::exception&){
            if(actor.part)rse::mode("StudioPart",0,0,E_INVALIDARG);
            actor.part=nullptr;
        }
    }
    // Стандартная проекция должна использовать глубину своей модели.
    // Общую маску начинаем только после полного непрозрачного прохода.
    // r_shadows включён ради сбора поз. В сравнении исходный кадр
    // соответствует r_shadows 0 даже при отсутствии опоры.
    // При активной маске не смешиваем её с проекцией движка без проверки опоры.
    if(!profileSettings().split && !rse::enhance::texturesOnly && profileSettings().light<=0)originalShadow();
}
}
#define ENTRY extern "C" __declspec(dllexport)
/// Перенаправляет только вызовы Studio v1. Неизвестные версии обрабатывает исходный клиент.
ENTRY int HUD_GetStudioModelInterface(int version,O out,Studio* api) {
    static auto next=callback<decltype(&HUD_GetStudioModelInterface)>("HUD_GetStudioModelInterface");
    if(!next)return 0;
    if(version!=1 || !api || !api->shadow)return next(version,out,api);
    studio=*api;
    originalShadow=studio.shadow;
    studio.shadow=shadow;
    if(api->setup && api->header){
        originalSetup=api->setup;
        originalHeader=api->header;
        studio.setup=setup;
        studio.header=header;
    }
    return next(version,out,&studio);
}
/// Сохраняет соглашение вызова клиента. Структуры передаются без интерпретации.
#define DELEGATE(T,fn,args,values) ENTRY T fn args { \
    static auto next=callback<decltype(&fn)>(#fn); \
    if(next)return next values; \
    return T(); }
// GoldSrc SDK, cl_enginefunc_t v7 и triangleapi_t v1. Считываем свет
// через LightAtPoint, сохраняя порядок и владение таблицами движка.
struct TriApi {int version; Draw preceding[16]; void (*lightAtPoint)(float*,float*);};
struct Engine {Draw preceding[82]; TriApi* tri;};
static TriApi* tri{};
ENTRY int Initialize(O a,int b){
    auto next=callback<decltype(&Initialize)>("Initialize");
    tri=b==7 && a?static_cast<Engine*>(a)->tri:nullptr;
    return next?next(a,b):0;
}
DELEGATE(O,CreateInterface,(const char* a,int* b),(a,b))
DELEGATE(void,HUD_Init,(),())
/// Возобновляет проверку текстур после загрузки карты.
ENTRY int HUD_VidInit() {
    rse::arc::reset();
    rse::studio::bsp::motion={};
#ifdef RSE_DIGITS
    poseCache={};
#endif
    silhouettes.clear();contacts.clear();
    rse::studio::supports.clear();
    rse::studio::bodies.clear();
    rse::studio::casters.clear();
    rse::material::restart();
    static auto next=callback<decltype(&HUD_VidInit)>("HUD_VidInit");
    return next?next():0;
}
#ifdef RSE_STUDENT_TRIAL
extern void renderStudent();
extern void releaseStudent();
/// Лабораторный проход выполняется до интерфейса и не меняет данные моделей.
ENTRY int HUD_Redraw(float a,int b) {
    static auto next=callback<decltype(&HUD_Redraw)>("HUD_Redraw");
    renderStudent();
    return next?next(a,b):0;
}
#else
DELEGATE(int,HUD_Redraw,(float a,int b),(a,b))
#endif
DELEGATE(int,HUD_UpdateClientData,(O a,float b),(a,b))
DELEGATE(void,HUD_Reset,(),())
DELEGATE(void,HUD_PlayerMove,(O a,int b),(a,b))
DELEGATE(void,HUD_PlayerMoveInit,(O a),(a))
DELEGATE(char,HUD_PlayerMoveTexture,(char* a),(a))
DELEGATE(void,IN_ActivateMouse,(),())
DELEGATE(void,IN_DeactivateMouse,(),())
DELEGATE(void,IN_Accumulate,(),())
DELEGATE(void,IN_ClearStates,(),())
DELEGATE(void,IN_MouseEvent,(int a),(a))
DELEGATE(void,CL_CreateMove,(float a,O b,int c),(a,b,c))
DELEGATE(int,CL_IsThirdPerson,(),())
DELEGATE(void,CL_CameraOffset,(float* a),(a))
DELEGATE(O,KB_Find,(const char* a),(a))
DELEGATE(void,CAM_Think,(),())
DELEGATE(void,V_CalcRefdef,(O a),(a))
/// Сохраняет только позы сущностей, которые клиент разрешил рисовать.
ENTRY int HUD_AddEntity(int a,O b,const char* c){
    static auto next=callback<decltype(&HUD_AddEntity)>("HUD_AddEntity");
    int accepted=next?next(a,b,c):0;
    if(accepted && c && *c=='*')rse::studio::bsp::motion.record(b,c);
    return accepted;
}
/// Обновляем группы перед расчётом поз, чтобы цвет и тень менялись в одном кадре.
ENTRY void HUD_CreateEntities(){
    static auto next=callback<Draw>("HUD_CreateEntities");
    if(next)next();
    if(rse::studio::profileSettings().light>0 && tri && tri->version==1 && tri->lightAtPoint)
        rse::studio::casters.room.update(tri->lightAtPoint);
}
DELEGATE(void,HUD_DrawNormalTriangles,(),())
/// Собирает непрозрачные модели до наложения частиц и прозрачных эффектов.
ENTRY void HUD_DrawTransparentTriangles() {
#ifdef RSE_ATLAS_TRACE
#ifdef RSE_ATLAS_RGB
    rse::trace::frame(rse::material::colorCount());
#else
    rse::trace::frame(rse::material::characterCount());
#endif
#endif
    const auto world=studio.modelByIndex?studio.modelByIndex(1):nullptr;
#ifdef RSE_FIXTURES
    if(world) rse::studio::drawFixtures(world->name);
#endif
    const auto& settings=rse::studio::profileSettings();
    if(world && settings.geometry>0 && !settings.split){
        rse::studio::casters.get(world->name,rse::studio::modPath());
        rse::studio::bsp::motion.resolve(rse::studio::casters.parts);
        rse::studio::brushPass.draw(rse::studio::casters.patches,std::min(1.f,settings.geometry*1.7f));
    }else rse::studio::bsp::motion.clear();
    if(!rse::enhance::texturesOnly || rse::studio::profileSettings().light>0)rse::studio::floorShadows(world?world->name:nullptr);
    if(!silhouettes.empty()){
        bool submitted=rse::shadow::submit([](void*){
            rse::studio::projectionState();
            glShadeModel(GL_SMOOTH);
            glPushMatrix();
            glTranslatef(0,0,.08f);
            for(auto c:contacts){
                glBegin(GL_TRIANGLE_FAN);
                glColor3f(.80f,.80f,.80f);
                glVertex3f(c.x,c.y,c.z);
                glColor3f(1,1,1);
                for(int k=0;k<=12;k++){
                    float angle=k*.52359878f;
                    glVertex3f(c.x+8*std::cos(angle),c.y+8*std::sin(angle),c.z);
                }
                glEnd();
            }
            glColor4f(.88f,.88f,.88f,1);
            glBegin(GL_TRIANGLES);
            for(auto p:silhouettes)glVertex3f(p.x,p.y,p.z);
            glEnd();
            glPopMatrix();
        },nullptr);
        static bool logged=false;
        if(!logged)rse::mode("ActorMask",unsigned(silhouettes.size()),unsigned(contacts.size()),submitted?S_OK:E_FAIL);
        logged=true;
        silhouettes.clear();contacts.clear();
    }
    rse::shadow::composite(rse::studio::profileSettings().split);
    const unsigned previous=rse::material::neuralCount();
    const unsigned priorSkins=rse::material::characterCount();
    // Замена GL-текстур сохраняется между кадрами для обеих половин.
    if(!rse::studio::profileSettings().split)rse::material::process();
    const unsigned skins=rse::material::characterCount();
    if(skins!=priorSkins)rse::mode("Character2x",skins,skins-priorSkins,S_OK);
#ifdef RSE_DETAIL_ATLAS
    if(skins!=priorSkins)rse::mode("Atlas4x",rse::material::fineCharacterCount(),skins,S_OK);
#endif
#ifdef RSE_ATLAS_RGB
    static unsigned previousRGB{};
    if(previousRGB!=rse::material::colorCount()){
        previousRGB=rse::material::colorCount();
        rse::mode("AtlasRGB",previousRGB,0,S_OK);
    }
#endif
    const unsigned ready=rse::material::neuralCount();
    if(ready && (!previous || previous/128!=ready/128))rse::mode("World2x",ready,rse::material::networkSize(),S_OK);
    static auto next=callback<Draw>("HUD_DrawTransparentTriangles");
    if(next)next();
    if(!rse::enhance::texturesOnly || rse::studio::profileSettings().light>0)rse::studio::illuminate();
    rse::studio::supports.clear();
    rse::studio::bodies.clear();
}
DELEGATE(void,HUD_StudioEvent,(O a,O b),(a,b))
DELEGATE(void,HUD_PostRunCmd,(O a,O b,O c,int d,double e,unsigned f),(a,b,c,d,e,f))
/// Удаляет ресурсы теней, пока контекст ещё принадлежит движку.
ENTRY void HUD_Shutdown() {
#ifdef RSE_SHELL
    wchar_t result[MAX_PATH]{};
    const auto n=GetEnvironmentVariableW(L"RSE_SHELL_STATS",result,MAX_PATH);
    if(n && n<MAX_PATH){
        FILE* log{};
        if(!_wfopen_s(&log,result,L"w")){
            std::fprintf(log,"%u",flexFrames);
            std::fclose(log);
        }
    }
#endif
#ifdef RSE_ATLAS_TRACE
    rse::trace::finish();
#endif
#ifdef RSE_STUDENT_TRIAL
    releaseStudent();
#endif
    rse::studio::brushPass.release();
    rse::shadow::release();
    rse::material::release();
    silhouettes.clear();contacts.clear();
    rse::studio::supports.clear();
    rse::studio::bodies.clear();
    rse::studio::casters.clear();
    static auto next=callback<Draw>("HUD_Shutdown");
    if(next)next();
}
DELEGATE(void,HUD_TxferLocalOverrides,(O a,O b),(a,b))
DELEGATE(void,HUD_ProcessPlayerState,(O a,O b),(a,b))
DELEGATE(void,HUD_TxferPredictionData,(O a,O b,O c,O d,O e,O f),(a,b,c,d,e,f))
DELEGATE(void,Demo_ReadBuffer,(int a,O b),(a,b))
DELEGATE(int,HUD_ConnectionlessPacket,(O a,O b,O c,O d),(a,b,c,d))
DELEGATE(int,HUD_GetHullBounds,(int a,O b,O c),(a,b,c))
DELEGATE(void,HUD_Frame,(double a),(a))
DELEGATE(int,HUD_Key_Event,(int a,int b,O c),(a,b,c))
DELEGATE(void,HUD_TempEntUpdate,(double a,double b,double c,O d,O e,Event f,Sound g),(a,b,c,d,e,f,g))
DELEGATE(O,HUD_GetUserEntity,(int a),(a))
DELEGATE(void,HUD_VoiceStatus,(int a,int b),(a,b))
DELEGATE(void,HUD_DirectorMessage,(int a,O b),(a,b))
DELEGATE(void,HUD_ChatInputPosition,(int* a,int* b),(a,b))
#undef DELEGATE
#undef ENTRY
