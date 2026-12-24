/**
 * Свет для движущихся моделей. Читает дерево карты при загрузке,
 * проверяет видимость от ламп до персонажа и распределяет плотность тени
 * между источниками. Рендереры отвечают за проекцию текущей позы.
 */
#include "pose.h"
#include <chrono>
#include "lighting.hpp"
#include <memory>
#include <cstdio>
#include <cstdlib>
namespace {
using namespace rse::bsp;
Bytes mapData;
std::unique_ptr<World> scene;
std::vector<Lamp> lights;
std::vector<RseRay> result,penumbra;
constexpr size_t diskSize=17;
bool soft;
// Детерминированный диск в координатах мира. Парные смещения дают нулевое
// среднее при любой плотности выборок и не дрожат при поворотах камеры.
constexpr float disk[diskSize][2]={
    {0,0},{.32f,.12f},{-.32f,-.12f},{-.13f,.38f},{.13f,-.38f},
    {.48f,-.36f},{-.48f,.36f},{.39f,.52f},{-.39f,-.52f},
    {.81f,.04f},{-.81f,-.04f},{-.06f,.83f},{.06f,-.83f},
    {.38f,-.89f},{-.38f,.89f},{.85f,.49f},{-.85f,-.49f}
};
float styles[256],elevation;
Vec point;
bool active;
unsigned reports;
void add(Vec p,float radius,float intensity){
    Vec d=p-point;
    float ds=dot(d,d),limit=radius*radius;
    if(!(intensity>0 && d.z>0 && ds<limit && limit>0))return;
    float fall=1-ds/limit;
    float e=intensity*fall*fall/(.25f+ds/limit);
    if(e<.006f || !scene->visible(point,p))return;
    float z=std::max(d.z+.45f*elevation,std::sqrt(ds)*.42f);
    if(result.size()<result.capacity())result.push_back({d.x/z,d.y/z,e});
}
}
void RseMap(const void* bytes,int length){
    scene.reset();active=false;reports=0;
    if(!bytes || length<=0 || length>64*1024*1024 || !std::getenv("RSE_POSE"))return;
    try{
        auto data=static_cast<const unsigned char*>(bytes);
        mapData.assign(data,data+length);
        scene=std::make_unique<World>(mapData);
        lights=sources(*scene);
        result.reserve(lights.size()+1024);
        penumbra.reserve((lights.size()+1024)*diskSize);
        soft=!std::getenv("RSE_HARD_SHADOW");
        std::fill_n(styles,256,1.f);
    }catch(const std::exception&){scene.reset();}
}
void RseStyle(unsigned n,float v){if(n<256)styles[n]=std::clamp(v,0.f,2.f);}
void RseBegin(const float* center,float h){
    result.clear();
    point={center[0],center[1],center[2]};
    elevation=h;
    active=scene && valid(point) && h>=0 && h<160;
}
void RseDynamic(const float* p,float r,const float* c){
    if(active)add({p[0],p[1],p[2]},r,std::clamp(std::max({c[0],c[1],c[2]}),0.f,2.f));
}
int RseRays(const RseRay** rays){
    if(!active)return 0;
    for(auto& l:lights)add(l.p,l.radius,styles[l.style]*dot(l.color,{.30f,.55f,.15f}));
    float total=.23f;
    for(auto& r:result)total+=r.alpha;
    for(auto& r:result)r.alpha=.62f*r.alpha/total;
    penumbra.clear();
    for(auto r:result){
        // Толщина проекции растёт пропорционально высоте вершины над полом.
        int samples=!soft?1:r.alpha>.22f?17:r.alpha>.09f?9:r.alpha>.025f?5:1;
        float width=.105f+.029f*std::sqrt(r.x*r.x+r.y*r.y);
        float scale=width*(samples==5?2.f:samples==9?1.35f:1.f);
        // При мультипликативном смешивании центр сохраняет исходную плотность.
        float a=1.f-std::pow(1.f-r.alpha,1.f/samples);
        for(int i=0;i<samples;i++)
            penumbra.push_back({r.x+scale*disk[i][0],r.y+scale*disk[i][1],a});
    }
    *rays=penumbra.data();
    if(!result.empty() && reports++<12 && std::getenv("RSE_POSE_TRACE")){
        if(auto f=std::fopen("rse-pose.log","a")){
            std::fprintf(f,"%d %.1f %.1f %.1f lamps=%zu projections=%zu first=%.2f %.2f %.3f\n",
                scene->version,point.x,point.y,point.z,lights.size(),result.size(),result[0].x,result[0].y,result[0].alpha);
            std::fclose(f);
        }
    }
    return int(penumbra.size());
}
#include "incident.inc"

#include "volume.inc"
