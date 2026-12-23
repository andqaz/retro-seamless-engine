/** Проверяет оценку шероховатости и смену направления блика при изменении освещения. */
#include "../goldsrc/surface_response.hpp"
#include "../goldsrc/room_field.hpp"
#include <cstdio>
using namespace rse::studio::bsp;
namespace {
float difference(float gloss,int sign){
    RoomField room;
    room.nodes={{{1,0,0},-1,-2,-2}};
    room.nx=room.ny=9;room.nz=1;
    room.energyGrid.resize(81);
    room.surfaces.push_back({{30,72,8},{1,0,0},{.7f,.7f,.7f},4096,gloss});
    room.energyGrid[38]={1,1,1};
    room.energyGrid[39]={1,1,1};
    room.energyGrid[38+9*sign]={1,1,1};
    size_t budget=1000;
    diffuseTransport(room,budget);
    return room.energyGrid[31].x-room.energyGrid[49].x;
}
}
int main(){
    auto metal=surfaceResponse("steel",{.5f,.5f,.5f},.03f);
    auto stone=surfaceResponse("rock",{.4f,.5f,.7f},.21f);
    if(metal.gloss<=stone.gloss || stone.albedo.z<=stone.albedo.x)return 1;
    float delta=difference(metal.gloss,1);
    if(delta<=difference(stone.gloss,1) || delta<=0 || std::abs(delta+difference(metal.gloss,-1))>.0001f)return 2;
    puts("Material response and reflection direction passed");
}
