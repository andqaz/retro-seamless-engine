/**
 * Переключаемые световые группы BSP30. Сравнивает отклик LightAtPoint
 * с предыдущим устойчивым состоянием вне зависимости от камеры.
 * Запоминает вклад группы только в освещённых ячейках поля.
 */
#pragma once
#include "floor_shadow.hpp"

namespace rse::studio::bsp {
using LightProbe=void(*)(float*,float*);
struct LightSwitch {
    struct Contribution {unsigned index; Point rgb;};
    std::vector<Contribution> samples;
    Lamp probe{};
    float reference{};
    bool initialized{},active{};
    unsigned confirmations{};
    bool candidate{};

    /// Все лампы одного стиля управляются вместе. Выбираем наиболее яркую.
    void add(const Lamp& lamp){
        if(lamp.power<=probe.power)return;
        probe=lamp;
        active=lamp.enabled;
    }
    /// Вклад несвязанных источников другого цвета отбрасывается проекцией
    /// на цвет лампы. Для холодного и тёплого белого учитывается яркость.
    bool poll(LightProbe query){
        if(!query || samples.empty())return false;
        float readings[3]{};
        for(int j=0;j<3;++j){
            float pos[]={probe.p.x+float(j-1)*14,probe.p.y,probe.p.z-8};
            float rgb[3]{};
            query(pos,rgb);
            Point value{rgb[0],rgb[1],rgb[2]};
            auto c=probe.color;
            float floor=std::min({c.x,c.y,c.z});
            if(floor<.4f){
                float mean=(c.x+c.y+c.z)/3;
                c=c-Point{mean,mean,mean};
            }
            readings[j]=dot(value,c)/std::max(.1f,dot(c,c));
            if(!std::isfinite(readings[j]))return false;
        }
        std::sort(readings,readings+3);
        float level=readings[1];
        // Сохранение может содержать состояние, противоположное флагу
        // при старте карты. Явно тёмный или ярко окрашенный отклик позволяет
        // восстановить его сразу. В неоднозначных случаях ждём перехода.
        bool colored=std::min({probe.color.x,probe.color.y,probe.color.z})<.4f;
        if(!initialized){
            reference=level;
            initialized=true;
            bool bright=colored && level>75.f;
            bool dark=!colored && level<8.f;
            if(!bright && !dark)return false;
            if(active==bright)return false;
            active=bright;
            return true;
        }
        float change=level-reference;
        if(std::abs(change)<12.f){confirmations=0;return false;}
        bool next=change>0;
        if(next!=candidate){confirmations=0;candidate=next;}
        if(++confirmations<2)return false;
        confirmations=0;
        reference=level;
        if(active==next)return false;
        active=next;
        return true;
    }
};
}
