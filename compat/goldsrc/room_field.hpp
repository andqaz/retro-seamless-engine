/**
 * Поле освещённости уровня BSP30. Расчёт выполняется при смене карты.
 * Лучи проверяются по узлам BSP, результат используется Studio и общим WGL.
 */
#pragma once
#include "light_switch.hpp"
#include "wall_bounce.hpp"
#ifndef RSE_CLASSIC_LIGHT
#include "diffuse_transport.hpp"
#endif
#include <cstdint>

namespace rse::studio::bsp {
struct Split {
    Point normal;
    float distance;
    int front,back;
};
/// При повреждённых циклах дерева возвращает отсутствие видимости.
inline bool clearRay(const std::vector<Split>& nodes,Point a,Point b,int node,int& budget){
    while(node>=0){
        if(--budget<0 || size_t(node)>=nodes.size())return false;
        auto& s=nodes[node];
        float x=dot(a,s.normal)-s.distance,y=dot(b,s.normal)-s.distance;
        if(x>=0 && y>=0){node=s.front;continue;}
        if(x<0 && y<0){node=s.back;continue;}
        Point mid=a+(b-a)*(x/(x-y));
        if(!clearRay(nodes,a,mid,x>=0?s.front:s.back,budget))return false;
        node=x>=0?s.back:s.front;a=mid;
    }
    return node!=-1;
}

/// Хранит положение и направление ламп в единицах карты, без привязки к игроку.
struct RoomField {
    std::vector<Lamp> lights;
    std::vector<Split> nodes;
    std::vector<WallPatch> patches;
#ifndef RSE_CLASSIC_LIGHT
    struct Wall {Point low,high,mean;};
    std::vector<Wall> walls;
    std::vector<DiffuseFace> surfaces;
    /// Сопоставляет пятно с ближайшей гранью в пределах погрешности трассировки.
    Point wallColor(Point hit)const{
        float nearest=64;
        Point tint{1,1,1};
        for(const auto& wall:walls){
            auto lo=wall.low,hi=wall.high;
            Point d=hit-Point{std::clamp(hit.x,lo.x,hi.x),std::clamp(hit.y,lo.y,hi.y),std::clamp(hit.z,lo.z,hi.z)};
            if(dot(d,d)>=nearest)continue;
            nearest=dot(d,d);
            auto m=wall.mean;
            tint=Point{.12f,.12f,.12f}+m*1.25f;
            tint=tint*(1/std::max({1.f,tint.x,tint.y,tint.z}));
        }
        return tint;
    }
#endif
    Point origin{};
    int nx{},ny{},nz{};
    float cell=16;
    std::vector<unsigned char> rgba;
    std::array<LightSwitch,32> groups{};
    std::vector<Point> energyGrid;
    int firstDirty=-1,lastDirty=-1;
    unsigned changes{};
    void encode(size_t i){
        auto channel=[](float e){
            e=std::max(e,0.f);
            return static_cast<unsigned char>(255.f*e/(.52f+e));
        };
        auto e=energyGrid[i];
        rgba[4*i]=channel(e.x);rgba[4*i+1]=channel(e.y);rgba[4*i+2]=channel(e.z);
    }
    /// Переключает цвет поля и источники проекций в одном кадре.
    void update(LightProbe query){
        if(energyGrid.empty() || rgba.empty())return;
        for(auto& group:groups){
            if(!group.poll(query))continue;
            for(auto& lamp:lights)if(lamp.style==group.probe.style)lamp.enabled=group.active;
            for(auto& sample:group.samples){
                size_t i=sample.index;
                energyGrid[i]=energyGrid[i]+sample.rgb*(group.active?1.f:-1.f);
                encode(i);
                int z=int(i)/(nx*ny);
                firstDirty=firstDirty<0?z:std::min(firstDirty,z);
                lastDirty=std::max(lastDirty,z);
            }
            ++changes;
        }
    }
    bool visible(Point a,Point b)const{
        int budget=192;
        return clearRay(nodes,a,b,0,budget);
    }
    /// Возвращает локальную энергию источника с плавной отсечкой по дальности.
    static float energy(const Lamp& lamp,Point p){
        Point d=p-lamp.p;
        float r2=dot(d,d),range=lamp.radius*lamp.radius;
        if(r2>=range)return 0;
        float cone=std::clamp(.25f+dot(lamp.axis,d)/std::sqrt(1+r2),0.f,1.f);
        if(dot(lamp.axis,lamp.axis)==0)cone=1;
#ifdef RSE_CLASSIC_LIGHT
        float fade=1-r2/range;
#else
        // Плавное завершение пучка без резкой границы у радиуса отсечки.
        float fade=1-r2*r2/(range*range);
#endif
        // У плафона есть мягкий центральный пучок и широкий рассеянный край.
        // Длина пучка зависит от высоты источника над принимающей точкой.
        float axial=std::max(0.f,dot(lamp.axis,d));
        float focus=1.f;
        if(axial>0){
            float width=26.f+.30f*axial;
            float lateral=std::max(0.f,r2-axial*axial);
            float core=1.f/(1.f+lateral/(width*width));
            focus=.71f+1.52f*core*core;
        }
        // Переключаемый свет уже частично учитывает исходная карта движка.
        float share=lamp.style?.62f:1.f;
#ifdef RSE_CLASSIC_LIGHT
        return lamp.power*.01f*cone*fade*fade*focus*share/(1+6*r2/range);
#else
        return lamp.power*.01f*cone*fade*fade*focus*share/(1+8*r2/range);
#endif
    }
    /// Оценивает центр светового пятна на ближайшей стене от потолочной
    /// панели. Лучи в мировой системе не смещаются вместе с наблюдателем.
    struct Pools {std::array<Point,4> points{};unsigned count{};};
    Pools wallPools(const Lamp& lamp)const{
        Pools result;
        if(lamp.axis.z>-.8f || lamp.power<65)return result;
        // Настенная засветка от потолочной лампы приходится на верхнюю
        // часть стены. Высота потолка в коридорах и залах сильно различается.
        float floor=0;
        while(floor<352 && visible(lamp.p,lamp.p-Point{0,0,floor+16}))floor+=16;
        if(floor<64)return result;
        Point center=lamp.p-Point{0,0,floor*.69f};
        float limit=std::min(196.f,floor*.70f);
        for(Point axis:{Point{1,0,0},Point{-1,0,0},Point{0,1,0},Point{0,-1,0}}){
            float low=0,high=limit;
            if(visible(center,center+axis*high))continue;
            for(int i=0;i<8;++i){
                float m=(low+high)*.5f;
                if(visible(center,center+axis*m))low=m;else high=m;
            }
            Point p=center+axis*(low-4.f);
            if(low<32 || !visible(lamp.p,p))continue;
            result.points[result.count++]=p;
        }
        return result;
    }
    /// Запекает освещение свободных ячеек. Альфа нормирует выборки у границ стен.
    void bake(Point low,Point high){
        auto size=high-low;
        if(!(size.x>0 && size.y>0 && size.z>0 && dot(size,size)<1.e10f) || lights.empty() || nodes.empty())return;
        double work=0;
        for(const auto& l:lights)work+=std::pow(2*l.radius,3.);
        cell=std::max({16.f,std::max({size.x,size.y,size.z})/190.f,float(std::cbrt(work/18000000.))});
        do{
            nx=int(size.x/cell)+2;ny=int(size.y/cell)+2;nz=int(size.z/cell)+2;
            if(nx*ny*nz<=1800000)break;
            cell*=1.25f;
        }while(true);
        origin=low-Point{cell,cell,cell}*.5f;
        energyGrid.assign(size_t(nx)*ny*nz,Point{});
        auto& sum=energyGrid;
        bool hasSwitches=false;
        size_t dynamicBudget=1000000;
        rgba.resize(sum.size()*4);
        size_t remaining=26000000;
        for(size_t index=0;index<lights.size();++index){
            auto& lamp=lights[index];
            if(lamp.style){
                groups.at(lamp.style-32).add(lamp);
                hasSwitches=true;
            }
            auto pools=wallPools(lamp);
            size_t firstPatch=patches.size();
            for(unsigned i=0;i<pools.count;++i){
                auto hit=pools.points[i];
                Point normal=lamp.p-hit;
                normal.z=0;
                float distance=std::sqrt(dot(normal,normal));
#ifdef RSE_CLASSIC_LIGHT
                if(distance>1)patches.push_back({hit,normal*(1/distance),index,std::clamp(distance*.68f,48.f,90.f)});
#else
                if(distance>1)patches.push_back({hit,normal*(1/distance),index,std::clamp(distance*.68f,48.f,90.f),wallColor(hit)});
#endif
            }
            auto center=(lamp.p-origin)*(1/cell);
            int r=int(lamp.radius/cell)+1;
            for(int z=std::max(0,int(center.z)-r);z<std::min(nz,int(center.z)+r+1);++z)
            for(int y=std::max(0,int(center.y)-r);y<std::min(ny,int(center.y)+r+1);++y)
            for(int x=std::max(0,int(center.x)-r);x<std::min(nx,int(center.x)+r+1);++x){
                if(!remaining--){rgba.clear();return;}
                Point p=origin+Point{x+.5f,y+.5f,z+.5f}*cell;
                float e=energy(lamp,p);
                if(pools.count && e>.001f){
                    float distance=1.e10f;
                    for(unsigned j=0;j<pools.count;++j){
                        Point offset=p-pools.points[j];
                        offset.z*=1.40f;
                        distance=std::min(distance,dot(offset,offset));
                    }
                    float strength=1.f/(1.f+distance/1650.f);
                    e+=std::min(lamp.power*.024f,2.3f)*strength*strength;
                }
                if(e<=.001f || !visible(lamp.p,p))e=0;
#ifdef RSE_CLASSIC_LIGHT
                // Вторичный путь не требует видимости самой лампы. Оба
                // участка проверяются отдельно, включая край перегородки.
                for(size_t j=firstPatch;j<patches.size();++j){
                    const auto& patch=patches[j];
                    float indirect=patch.irradiance(p,lamp);
                    if(indirect>.001f && visible(patch.center,p))e+=indirect;
                }
                if(e<=.001f)continue;
                size_t i=(z*ny+y)*nx+x;
                if(lamp.style){
                    if(!dynamicBudget--){rgba.clear();energyGrid.clear();return;}
                    groups[lamp.style-32].samples.push_back({unsigned(i),lamp.color*e});
                }
                if(lamp.enabled)sum[i]=sum[i]+lamp.color*e;
            }
        }
#else
                Point light=lamp.color*e;
                // Вторичный путь не требует видимости самой лампы. Оба
                // участка проверяются отдельно, включая край перегородки.
                for(size_t j=firstPatch;j<patches.size();++j){
                    const auto& patch=patches[j];
                    float indirect=patch.irradiance(p,lamp);
                    if(indirect>.001f && visible(patch.center,p)){
                        light=light+patch.reflected(lamp)*(indirect*2.35f);
                        e+=indirect;
                    }
                }
                if(e<=.001f)continue;
                size_t i=(z*ny+y)*nx+x;
                if(lamp.style){
                    if(!dynamicBudget--){rgba.clear();energyGrid.clear();return;}
                    groups[lamp.style-32].samples.push_back({unsigned(i),light});
                }
                if(lamp.enabled)sum[i]=sum[i]+light;
            }
        }
        diffuseTransport(*this,dynamicBudget);
#endif
        for(size_t i=0;i<sum.size();++i){
            Point p=origin+Point{float(i%nx)+.5f,float(i/nx%ny)+.5f,float(i/nx/ny)+.5f}*cell;
            if(!visible(p,p))continue;
            encode(i);
            rgba[4*i+3]=255;
        }
        if(!hasSwitches)std::vector<Point>().swap(energyGrid);
    }
};
}
