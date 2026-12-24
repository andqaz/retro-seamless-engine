/**
 * Проверяет очередь DirectDraw без запуска игры. Подмена пикселей во время
 * расчёта и повторная запись не должны приводить к применению старой карты.
 */
#include "../../guest/rsed3d/legacy7.hpp"
#include "../enhance/async_scale7.hpp"
namespace rse7 { Surface* surfaces[textureSlots]{}; }
int main(){
    using namespace rse7;
    SetEnvironmentVariableA("RSE_TEXTURE_CACHE","1");
    SetEnvironmentVariableA("RSE_SURFACE_CNN","1");
    rse::enhance::texturesOnly=true;
    Surface s{};
    s.width=s.height=64;
    s.pitch=256;
    std::vector<BYTE> pixels(s.pitch*s.height,255);
    s.data=pixels.data();
    surfaces[0]=&s;
    for(bool stale:{false,true}){
        s.resident=false;
        scaling::reset(s);
        Sleep(200);
        if(scaling::poll(s,22) || !scaling::queue().slots[0].pending)return 1;
        if(stale)pixels[0]=0;
        Sleep(110);
        for(int i=0;i<500 && !scaling::queue().slots[0].pending->done.load();++i)Sleep(10);
        auto job=scaling::poll(s,22);
        if(stale?job!=nullptr:(!job || job->result.size()!=16*pixels.size()))return 2;
    }
    s.resident=true;
    scaling::reset(s);
    return scaling::queue().slots[0].skip?0:3;
}
