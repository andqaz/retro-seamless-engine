/**
 * Оценка первого переотражения энергии ламп через дерево BSP.
 * Пробные лучи находят препятствия, а вторичные источники учитывают
 * цвет и переключаемый слой родительской лампы. Расчёт только при подготовке.
 */
#pragma once
#include "world.hpp"

namespace rse::bsp {
/// Сферический источник. Вторичные излучатели имеют ориентированную полусферу.
struct Lamp {
    Vec p,color;
    float radius;
    unsigned style;
    Vec axis{};
    float power=1;
    bool flame=false;
};
/// Добавляет до шести вторичных источников на лампу с проверкой видимости.
inline std::vector<Lamp> scattered(const World& world,const std::vector<Lamp>& primary){
    auto lights=primary;
    constexpr Vec directions[]={{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    for(const auto& lamp:primary){
        float reach=std::min(lamp.radius*.68f,210.f);
        for(auto dir:directions){
            Vec hit{},normal{};
            if(!world.surface(lamp.p,lamp.p+dir*reach,hit,normal))continue;
            Vec delta=hit-lamp.p;
            float d2=dot(delta,delta);
            float angle=-dot(normal,dir);
            if(d2<9 || angle<.1f)continue;
            float weight=.32f*angle/(1+5*d2/(lamp.radius*lamp.radius));
            Vec tint=lamp.color*.92f+Vec{.08f,.08f,.08f};
            lights.push_back({hit+normal*4,tint,std::min(320.f,lamp.radius*.85f),lamp.style,normal,weight});
        }
    }
    return lights;
}
}