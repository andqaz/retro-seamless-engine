/**
 * Проверяет мировые проекции независимо от видеодрайвера и игровых файлов.
 * Положение источника должно менять направление, перегородка — перекрывать луч.
 */
#include "../goldsrc/room_field.hpp"
#include "../goldsrc/actor_shadow.hpp"
#include <cstdio>
#include <stdexcept>

using namespace rse::studio::bsp;

namespace {
float redChannel=55;
void probe(float*,float* rgb){
    rgb[0]=redChannel;
    rgb[1]=rgb[2]=60;
}
// Над полом z=0 находится столешница z=36, заканчивающаяся при x=0.
// У сидящей фигуры начало координат на столе, ноги за его краем.
void checkReceiver(){
    RoomField room;
    room.nodes={{{0,0,1},0,1,-1},{{1,0,0},0,2,-2},{{0,0,1},36,-2,3},{{0,0,1},32,-1,-2}};
    rse::studio::ActorProjection model;
    float z{};
    bool conflict{};
    model.pose={{-16,0,2},{-8,4,60}};
    if(!model.receiver(room,{10,0,36},z,conflict) || !conflict || std::abs(z)>.02f)
        throw std::runtime_error("Seated pose projected through torso");
    model.pose={{10,0,36},{10,0,89}};
    if(!model.receiver(room,{10,0,36},z,conflict) || conflict || std::abs(z-36)>.02f)
        throw std::runtime_error("Lost elevated support");
    model.pose={{10,0,34}};
    if(!model.receiver(room,{10,0,36},z,conflict) || conflict)
        throw std::runtime_error("Small floor penetration");
    model.pose={{10,0,31}};
    if(model.receiver(room,{10,0,36},z,conflict) || !conflict)
        throw std::runtime_error("Invalid fallback to tabletop");
}

// Основание стула перекрывает одну из четырёх проб вокруг центра.
// На расстоянии от него обе ступни стоят на ровном полу.
void checkChairBase(){
    RoomField room;
    room.nodes={{{0,0,1},0,1,-1},{{1,0,0},2,2,-2},{{0,0,1},6,-2,-1}};
    rse::studio::ActorProjection model;
    model.pose={{-14,5,.5f},{-14,-5,1},{0,0,48}};
    float z{};
    bool conflict{};
    if(model.ground(room,{0,0,0},z))throw std::runtime_error("Expected blocked center");
    if(!model.receiver(room,{0,0,0},z,conflict) || !conflict || std::abs(z)>.02f)
        throw std::runtime_error("No floor under seated feet");
    model.pose={{-14,5,38}};
    if(model.receiver(room,{0,0,0},z,conflict))throw std::runtime_error("Head selected floor");
    model.hasBasis=true;
    model.beginModel(nullptr);
    if(model.hasBasis)throw std::runtime_error("Shadow state crossed model boundary");
}

void checkSwitch(){
    RoomField field;
    field.nodes={{{1,0,0},0,-2,-1}};
    field.lights=lamps(R"({"classname" "light" "_light" "255 0 0" "style" "32" "targetname" "test" "spawnflags" "1" "origin" "24 12 32"}
        {"classname" "light" "_light" "160 0 0" "style" "32" "targetname" "test" "spawnflags" "1" "origin" "64 12 32"}
        {"classname" "light" "_light" "0 10 80" "origin" "24 16 24"})");
    field.bake({0,0,0},{128,64,64});
    if(field.lights.size()!=3 || field.rgba.empty())throw std::runtime_error("Missing switchable lamps");
    auto before=field.rgba;
    field.update(probe);
    redChannel=185;
    field.update(probe);
    if(field.changes)throw std::runtime_error("Unstable probe");
    field.update(probe);
    if(!field.lights[0].enabled || !field.lights[1].enabled || field.rgba==before ||
       field.firstDirty<0 || field.lastDirty<field.firstDirty)throw std::runtime_error("Missing light update");
    for(size_t i=0;i<before.size();i++)if(i%4!=0 && field.rgba[i]!=before[i])
        throw std::runtime_error("Unrelated color changed");
    redChannel=55;
    field.update(probe);field.update(probe);
    if(field.changes!=2 || field.rgba!=before)throw std::runtime_error("Residual after shutdown");
    auto& group=field.groups[0];
    group.initialized=false;
    redChannel=185;
    field.update(probe);
    if(!group.active || field.rgba==before)throw std::runtime_error("Bright startup");
    redChannel=55;
    field.update(probe);field.update(probe);
    if(group.active || field.rgba!=before)throw std::runtime_error("Restored switch");
}

// Плоскости x=0 и z=0 образуют угол с одной переключаемой лампой.
void checkIndirectSwitch(){
    RoomField field;
    field.nodes={{{1,0,0},0,1,-1},{{0,0,1},0,-2,-1}};
    field.lights={{{64,16,128},150,{1,0,0},{0,0,-1},200,32,false}};
    field.bake({0,0,0},{160,64,160});
    if(field.patches.empty())throw std::runtime_error("No wall patch");
    auto dark=field.rgba;
    redChannel=55;
    field.update(probe);
    redChannel=185;
    field.update(probe);field.update(probe);
    if(field.rgba==dark)throw std::runtime_error("No reflected room response");
    redChannel=55;
    field.update(probe);field.update(probe);
    if(field.rgba!=dark)throw std::runtime_error("Residual wall illumination");
}

void checkBounce(){
    RoomField field;
    field.nodes={{{1,0,0},0,-2,-1}};
    field.lights={{{32,16,96},100,{1,.3f,.2f},{0,0,-1},160}};
    field.patches={{{4,16,64},{1,0,0},0,70}};
    Point p{24,16,30};
    auto ray=reflectedLight(field,p);
    if(ray.direction.x<=0 || ray.intensity<=0 || ray.color.x<=ray.color.y)
        throw std::runtime_error("Reflected energy");
    const auto& patch=field.patches.front();
    float nearWall=patch.irradiance(p,field.lights.front());
    if(nearWall<=0 || patch.irradiance({-4,16,30},field.lights.front())!=0 ||
       patch.irradiance({110,16,30},field.lights.front())>=nearWall)
        throw std::runtime_error("Invalid secondary falloff");
    field.lights[0].enabled=false;
    if(reflectedLight(field,p).intensity!=0)throw std::runtime_error("Stale reflection");
    rse::studio::PoseProfile body,head;
    body.append({{2,3,5},{4,3,10}},{});
    head.append({{7,3,58}},{});
    body.merge(head);
    struct Band{float x,y,z,width;};
    std::array<Band,4> bands{};
    if(body.resolve(bands)!=58 || bands.back().x!=7)throw std::runtime_error("Pose bounds");
}

std::vector<Point> shadow(float x,bool wall){
    std::vector<Triangle> room{{{-8,-8,0},{8,-8,0},{8,8,0}},{{-8,-8,0},{8,8,0},{-8,8,0}}};
    if(wall)room.push_back({{6,-12,0},{6,12,0},{6,0,40}});
    std::vector<Point> output;
    projectBrush(room,{{{x,0,24},60}},{{-1,-1,6},{1,-1,6},{0,1,6}},
                 {-1,-1,0},{1,1,6},output);
    return output;
}
}

/// Код 1 означает нарушение условий освещения или выход тени за пределы пола.
int main() try {
    const auto pair=lamps(R"({"classname" "light" "_light" "255 168 32 50" "origin" "0 0 0"}
        {"classname" "light" "_light" "255 168 32 200" "origin" "0 0 0"})");
    if(pair.size()!=2 || pair[1].radius<=pair[0].radius || pair[1].color.z>=pair[1].color.y)
        throw std::runtime_error("Lamp range or tint");
    for(const auto& lamp:pair){
        float previous=RoomField::energy(lamp,{});
        for(int i=1;i<=100;++i){
            float value=RoomField::energy(lamp,{lamp.radius*(float(i)/100.f),0,0});
            if(!(value>=0 && value<previous))throw std::runtime_error("Non-monotonic falloff");
            previous=value;
        }
        if(previous!=0)throw std::runtime_error("Light beyond cutoff");
    }
    checkReceiver();
    checkChairBase();
    checkSwitch();
    checkBounce();
    checkIndirectSwitch();
    const auto parsed=lamps(R"({"classname" "light" "_light" "50 120 60" "origin" "12 0 24"}
        {"classname" "light" "targetname" "switch" "_light" "90" "origin" "0 0 80"})");
    if(parsed.size()!=1 || parsed.front().power!=120)throw std::runtime_error("Lamp selection");
    for(float x:{-12.f,12.f,-24.f,24.f}){
        const auto mesh=shadow(x,false);
        if(mesh.empty())throw std::runtime_error("Missing footprint");
        for(auto p:mesh)
            if(p.x*x>=0 || std::abs(p.x)>8.001f || p.z!=0)throw std::runtime_error("Invalid footprint");
    }
    if(!shadow(12,true).empty())throw std::runtime_error("Light through wall");
    RoomField room;
    room.nodes={{{1,0,0},0,-2,-1}};
    room.lights={{{32,16,16},80,{1,.25f,.1f},{0,0,-1},128}};
    room.bake({-16,0,0},{128,32,32});
    auto sample=[&](int x,int channel){return room.rgba.at(4*x+channel);};
    if(sample(0,3)!=0 || sample(3,3)!=255 || sample(3,0)<=sample(3,2) || sample(3,0)<=sample(8,0))
        throw std::runtime_error("Room occlusion, tint or falloff");
    puts("Lamp direction, floor boundaries and occlusion passed");
    return 0;
} catch(const std::exception& e){
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
