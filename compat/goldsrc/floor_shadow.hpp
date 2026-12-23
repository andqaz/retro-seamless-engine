/**
 * Геометрия теней неподвижных кистей BSP30. Выбирает видимую лампу
 * над предметом и обрезает проекцию по реальным граням пола при загрузке.
 * Камера и буфер глубины в вычислении положения тени не участвуют.
 */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace rse::studio::bsp {
struct Point {float x,y,z;};
struct Lamp {Point p;float power;Point color{1,1,1};Point axis{};float radius=236;unsigned style{};bool enabled=true;};
struct Triangle {Point a,b,c;};

inline Point operator-(Point a,Point b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Point operator+(Point a,Point b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Point operator*(Point a,float t){return {a.x*t,a.y*t,a.z*t};}
inline float dot(Point a,Point b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Point cross(Point a,Point b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float side(Point a,Point b,Point p){return cross(b-a,p-a).z;}

/// Читает свет и начальные состояния групп BSP. Неизвестные стили остаются у движка.
inline std::vector<Lamp> lamps(std::string_view text){
    std::vector<Lamp> result;
    for(size_t pos=0;result.size()<1024;){
        auto begin=text.find('{',pos);
        if(begin==text.npos)break;
        auto end=text.find('}',begin);
        if(end==text.npos)break;
        pos=end+1;
        auto entity=text.substr(begin,end-begin);
        if(entity.find("\"light\"")==text.npos)continue;
        auto field=[&](std::string_view name){
            auto key=entity.find(name);
            if(key==entity.npos)return std::string{};
            auto first=entity.find('"',key+name.size());
            if(first==entity.npos)return std::string{};
            return std::string(entity.substr(first+1,entity.find('"',first+1)-first-1));
        };
        if(field("\"classname\"")!="light")continue;
        auto style=field("\"style\"");
        unsigned group=0;
        if(!style.empty() && style!="0"){
            if(style.size()>2 || style.find_first_not_of("0123456789")!=style.npos)continue;
            group=unsigned(std::stoi(style));
            if(group<32 || group>=64)continue;
        }
        if(!group && !field("\"targetname\"").empty())continue;
        unsigned flags{};
        std::istringstream(field("\"spawnflags\""))>>flags;
        Point p{};
        std::istringstream origin(field("\"origin\"")),color(field("\"_light\""));
        float r{},g{},b{},power{};
        if(!(origin>>p.x>>p.y>>p.z) || !(color>>r) || !(dot(p,p)<1.e10f))continue;
        power=r;Point tint{1,1,1};
        if(color>>g>>b){
            power=std::max({r,g,b});
            if(power>0 && r>=0 && g>=0 && b>=0)tint=Point{r,g,b}*(1/power);
            float gain{};
            if(color>>gain)power*=gain/255.f;
        }
#ifdef RSE_CLASSIC_LIGHT
        if(power>0 && power<65536)result.push_back({p,power,tint,{},group?416.f:236.f,group,!group || !(flags&1)});
#else
        if(power>0 && power<65536)result.push_back({p,power,tint,{},std::clamp(std::sqrt(power)*(group?28.f:22.f),96.f,448.f),group,!group || !(flags&1)});
#endif
    }
    return result;
}

/// Пересечение отрезка до лампы с непрозрачной геометрией уровня.
inline bool blocked(Point start,Point ray,const Triangle& t){
    const Point u=t.b-t.a,v=t.c-t.a,h=cross(ray,v),s=start-t.a;
    float det=dot(u,h);
    if(std::abs(det)<.00001f)return false;
    float a=dot(s,h)/det;
    if(a<0 || a>1)return false;
    auto q=cross(s,u);
    float b=dot(ray,q)/det,d=dot(v,q)/det;
    return b>=0 && a+b<=1 && d>.001f && d<.999f;
}

/// Отсекает выступы за край площадки. На выходе только треугольники внутри неё.
inline void clipFloor(Triangle projected,Triangle floor,std::vector<Point>& out){
    std::array<Point,8> poly{projected.a,projected.b,projected.c},next{};
    size_t size=3;
    Point a=floor.c;
    for(auto b:{floor.a,floor.b,floor.c}){
        Point prev=poly[size-1];
        float u=side(a,b,prev);
        size_t n=0;
        for(size_t i=0;i<size;++i){
            float v=side(a,b,poly[i]);
            if((u<0)!=(v<0))next[n++]=prev+(poly[i]-prev)*(u/(u-v));
            if(v>=0)next[n++]=poly[i];
            prev=poly[i];u=v;
        }
        if(n<3)return;
        size=n;poly=next;a=b;
    }
    for(size_t i=2;i<size;++i)
        if(std::abs(side(poly[0],poly[i-1],poly[i]))>.001f)
            out.insert(out.end(),{poly[0],poly[i-1],poly[i]});
}

/// Проецирует одну кисть на ближайший горизонтальный пол. Без подходящей
/// лампы или пола сохраняет исходную светотень карты.
inline void projectBrush(const std::vector<Triangle>& world,const std::vector<Lamp>& lights,
                         const std::vector<Point>& brush,Point low,Point high,std::vector<Point>& out,unsigned style=0){
    auto center=(low+high)*.5f;
    float z=low.z-72.f;
    for(auto t:world){
        if(t.a.z!=t.b.z || t.a.z!=t.c.z || t.a.z<=z || t.a.z>low.z+2.f)continue;
        if(side(t.a,t.b,center)>=0 && side(t.b,t.c,center)>=0 && side(t.c,t.a,center)>=0)z=t.a.z;
    }
    if(z<=low.z-72.f)return;
    Point source{};
    float best=0;
    for(auto lamp:lights){
        if(lamp.style!=style)continue;
        auto ray=lamp.p-center;
        if(lamp.p.z<high.z+8 || dot(ray,ray)>512.f*512.f)continue;
        if(dot(lamp.axis,ray)>0 || dot(ray,ray)>lamp.radius*lamp.radius)continue;
        float score=lamp.power/(1.f+dot(ray,ray));
        if(score<=best || std::any_of(world.begin(),world.end(),[&](Triangle t){return blocked(center,ray,t);}))continue;
        source=lamp.p;best=score;
    }
    if(!best)return;
    std::vector<Point> footprint;
    for(auto p:brush){
        if(source.z-p.z<4 || p.z<z-2)return;
        auto q=source+(p-source)*((source.z-z)/(source.z-p.z));
        q.z=z;
        if(dot(q-p,q-p)>256.f*256.f)return;
        footprint.push_back(q);
    }
    for(auto t:world){
        if(t.a.z!=z || t.b.z!=z || t.c.z!=z)continue;
        if(std::max({t.a.x,t.b.x,t.c.x})<low.x-256 || std::min({t.a.x,t.b.x,t.c.x})>high.x+256 ||
           std::max({t.a.y,t.b.y,t.c.y})<low.y-256 || std::min({t.a.y,t.b.y,t.c.y})>high.y+256)continue;
        for(size_t i=2;i<footprint.size();i+=3){
            clipFloor({footprint[i-2],footprint[i-1],footprint[i]},t,out);
            if(out.size()>300000)throw std::length_error("BSP shadow budget");
        }
    }
}
}
