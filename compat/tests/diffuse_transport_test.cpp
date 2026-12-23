/** Проверка двух отражений, сохранения цвета и выключения группы в синтетической комнате. */
#include "../goldsrc/room_field.hpp"
#include <stdexcept>
#include <cstdio>
using namespace rse::studio::bsp;
namespace {
float signal=20;
void readLight(float*,float* rgb){rgb[0]=signal;rgb[1]=rgb[2]=10;}
RoomField scene(bool second,bool barrier){
    RoomField room;
    room.nodes={{{1,0,0},32,-2,-2}};
    if(barrier)room.nodes.front().front=-1;
    room.nx=room.ny=6;room.nz=1;
    room.energyGrid.resize(36);room.rgba.resize(36*4);
    room.surfaces.push_back({{6,8,8},{1,0,0},{.8f,.1f,.1f},4096});
    if(second)room.surfaces.push_back({{40,6,8},{0,1,0},{.7f,.7f,.7f},4096});
    auto& group=room.groups.front();
    group.add({{8,8,8},100,{1,0,0},{},128,32,false});
    group.samples.push_back({0,{1,1,1}});
    size_t budget=10000;
    diffuseTransport(room,budget);
    signal=20;room.update(readLight);
    signal=160;room.update(readLight);room.update(readLight);
    return room;
}
}
int main(){
    constexpr int target=18;
    auto room=scene(true,false);
    auto v=room.energyGrid[target];
    if(!(v.x>0 && v.x>5*v.y && v.y>0))throw std::runtime_error("Missing color transfer");
    if(scene(false,false).energyGrid[target].x || scene(true,true).energyGrid[target].x)
        throw std::runtime_error("Leak through barrier or missing reflector");
    signal=20;room.update(readLight);room.update(readLight);
    for(auto p:room.energyGrid)if(dot(p,p)>1.e-10f)throw std::runtime_error("Residual light");
    std::puts("Two bounces, RGB, obstruction, switching passed");
}
