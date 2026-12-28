/**
 * Статические источники тени из локальной карты BSP30. Использует имя мира
 * из Studio API. Готовит геометрию один раз при смене уровня или контекста.
 * Движущиеся и разрушаемые объекты остаются на динамическом проходе.
 */
#pragma once
#include "../frame_clock.hpp"
#include <gl/GL.h>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string_view>
#include <stdexcept>
#include "room_field.hpp"
#include "brush_motion.hpp"

#include "bsp_sources.hpp"
namespace rse::studio {
namespace bsp {
using Footprints=std::array<std::vector<Point>,32>;
/// Загружает только непрозрачные неподвижные кисти. Не включает потолки и объёмы уровня.
inline std::vector<Point> load(const std::filesystem::path& path,RoomField& room,Footprints& extra,std::vector<ArcPatch>& patches,MovingParts& parts){
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input)return {};
    const auto length=input.tellg();
    if(length<124 || length>64*1024*1024)return {};
    Bytes data(static_cast<size_t>(length));
    if(!input.seekg(0).read(reinterpret_cast<char*>(data.data()),length) || read<int>(data,0)!=30)return {};
    auto entities=section(data,0),points=section(data,3),faces=section(data,7),
         edges=section(data,12),indices=section(data,13),models=section(data,14);
    if(entities.empty() || entities.size()>2097152 || models.size()>64*512)return {};
    std::string_view text(reinterpret_cast<const char*>(entities.data()),entities.size());
    room.lights=lamps(text);
    auto planes=section(data,1),tex=section(data,2),info=section(data,6);
    visibility(room,section(data,5),planes);
    std::vector<Point> polygon;
    auto geometry=[&](size_t id,bool moving=false)->std::vector<Point>{
        std::vector<Point> triangles;
        BrushCurves curves;
        size_t first=read<unsigned>(models,id*64+56),count=read<unsigned>(models,id*64+60);
        if(first>faces.size()/20 || count>faces.size()/20-first)return {};
        for(size_t i=first;i<first+count;++i){
            size_t start=read<unsigned>(faces,i*20+4),n=read<unsigned short>(faces,i*20+8);
            if(n<3 || n>512 || start>indices.size()/4 || n>indices.size()/4-start)return {};
            polygon.clear();
            std::array<unsigned short,512> vertexIds;
            Point root{},last{};
            for(size_t j=0;j<n;++j){
                int edge=read<int>(indices,4*(start+j));
                if(edge==INT_MIN || size_t(std::abs(edge))>=edges.size()/4)return {};

                auto index=read<unsigned short>(edges,4*std::abs(edge)+(edge<0?2:0));
                vertexIds[j]=index;
                auto p=read<Point>(points,12*index);
                if(!(std::abs(p.x)<65536 && std::abs(p.y)<65536 && std::abs(p.z)<65536))return {};
                polygon.push_back(p);
                if(j==0)root=p;
                if(j>=2)triangles.insert(triangles.end(),{root,last,p});
                last=p;
            }
            if(n>=4 && !read<int>(info,40u*read<unsigned short>(faces,i*20+10)+36)){
                auto normal=read<Point>(planes,20u*read<unsigned short>(faces,i*20));
                if(read<unsigned short>(faces,i*20+2))normal=normal*(-1.f);
                curves.addFace(polygon,vertexIds.data(),normal);
            }
            if(!moving)emitter(room,tex,info,planes,faces,i*20,polygon);
            if(triangles.size()>300000)return {};
        }
        if(moving){
            std::vector<ArcPatch> local;
            curves.finish(local);
            if(!local.empty())parts.emplace(unsigned(id),std::move(local));
        }else curves.finish(patches);
        return triangles;
    };
    if(models.size()<64)return {};
    auto mesh=geometry(0);
    room.bake(read<Point>(models,0),read<Point>(models,12));
    std::vector<Triangle> world;
    for(size_t i=2;i<mesh.size();i+=3){
        Triangle t{mesh[i-2],mesh[i-1],mesh[i]};
        if(t.a.z==t.b.z && t.b.z==t.c.z && std::abs(side(t.a,t.b,t.c))<.001f)continue;
        if(side(t.a,t.b,t.c)<0)std::swap(t.b,t.c);
        world.push_back(t);
    }
    std::vector<Point> triangles;
    for(size_t id=1;id<models.size()/64;++id){
        auto at=text.find("\"*"+std::to_string(id)+"\"");
        if(at==text.npos)continue;
        auto begin=text.rfind('{',at),end=text.find('}',at);
        if(begin==text.npos || end==text.npos)continue;
        auto entity=text.substr(begin,end-begin);
        if(entity.find("func_")!=entity.npos){
            bool moving=false;
            for(auto kind:{"func_rotating","func_door","func_train","func_tracktrain","func_plat","func_pendulum","func_pushable"})
                if(entity.find(kind)!=entity.npos)moving=true;
            if(moving){geometry(id,true);continue;}
        }
        if(entity.find("\"func_wall\"")==text.npos ||
           entity.find("\"rendermode\"")!=text.npos || entity.find("\"targetname\"")!=text.npos)continue;
        auto low=read<Point>(models,id*64),high=read<Point>(models,id*64+12);
        if(!(low.x<=high.x && low.y<=high.y && low.z<=high.z))continue;
        if(high.x-low.x>192 || high.y-low.y>192 || high.z-low.z>120)continue;
        auto brush=geometry(id);
        if(brush.empty() || brush.size()>6000)continue;
        projectBrush(world,room.lights,brush,low,high,triangles);
        std::array<bool,32> used{};
        auto center=(low+high)*.5f;
        for(auto& lamp:room.lights){
            if(!lamp.style || used[lamp.style-32])continue;
            if(dot(lamp.p-center,lamp.p-center)>lamp.radius*lamp.radius)continue;
            used[lamp.style-32]=true;
            projectBrush(world,room.lights,brush,low,high,extra[lamp.style-32],lamp.style);
        }
    }
    return triangles;
}
}
/// Хранит один список GPU в активном WGL-контексте, без чтения диска на кадр.
struct FloorShadows {
    std::vector<bsp::ArcPatch> patches;
    bsp::MovingParts parts;
    std::string level;
    HGLRC owner{};
    bsp::RoomField room;
    GLuint list{},volume{};
    std::array<GLuint,32> switched{};
    /// Компилирует только непустую геометрию. Группы можно переключать без пересборки.
    static GLuint compile(const std::vector<bsp::Point>& vertices){
        if(vertices.empty())return 0;
        auto id=glGenLists(1);
        if(id){
            glNewList(id,GL_COMPILE);
            glBegin(GL_TRIANGLES);
            for(auto p:vertices)glVertex3f(p.x,p.y,p.z);
            glEnd();
            glEndList();
        }
        return id;
    }
    void clear(){
        if(list && owner==wglGetCurrentContext())glDeleteLists(list,1);
        if(volume && owner==wglGetCurrentContext())glDeleteTextures(1,&volume);
        if(owner==wglGetCurrentContext())for(auto id:switched)if(id)glDeleteLists(id,1);
        switched={};volume=0;room={};
        list=0;
        parts.clear();patches.clear();level.clear();
    }
    /// Переиспользует геометрию уровня. Возвращает 0 при отсутствии подходящих объектов.
    GLuint get(const char* name,const std::filesystem::path& mod) {
        if(!name || !wglGetCurrentContext())return 0;
        std::string_view world(name,strnlen(name,64));
        if(world.size()<10 || world.size()>=64 || world.substr(0,5)!="maps/" ||
           world.substr(world.size()-4)!=".bsp" || world.find("..")!=world.npos ||
           world.find_first_of("\\:/",5)!=world.npos)return 0;
        if(owner==wglGetCurrentContext() && world==level)return list;
        clear();
        owner=wglGetCurrentContext();
        level=world;
        try {
            auto file=mod/level;
            std::error_code error;
            if(!std::filesystem::is_regular_file(file,error))file=mod.parent_path()/L"valve"/level;
            bsp::Footprints extra;
            auto vertices=bsp::load(file,room,extra,patches,parts);
            mode("BrushArcs",unsigned(patches.size()),unsigned(parts.size()),S_OK);
            list=compile(vertices);
            for(size_t i=0;i<switched.size();++i)switched[i]=compile(extra[i]);
            mode("FloorShadows",unsigned(vertices.size()/3),list?1:0,list?S_OK:S_FALSE);
        } catch(const std::exception&){
            mode("FloorShadows",0,0,E_FAIL);
        }
        return list;
    }
};
inline thread_local FloorShadows casters;
}