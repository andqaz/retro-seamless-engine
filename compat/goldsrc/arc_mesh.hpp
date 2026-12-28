/**
 * Перестраивает команды Studio v10 в памяти клиента. Переносит только
 * массивы вершин и индексов, оставляя скелет и анимации по прежним адресам смещений.
 */
#pragma once
#include "curve_gate.hpp"
#include "contour.hpp"
#include "arc_strip.hpp"
#include "arc_joint.hpp"
#include "arc_regions.hpp"
#include "arc_rings.hpp"
#include <cstring>

namespace rse::arc {
class MeshCopy {
    using Byte=unsigned char;
    std::vector<Byte> data;
    size_t size{};
    unsigned added{};
    bool humanoid{};
    std::array<Region,256> regions{};
    std::unordered_map<size_t,std::vector<JointEdge>> joints;
    template<class T=unsigned> T get(size_t pos)const{
        if(pos>size || size-pos<sizeof(T))throw std::invalid_argument("Studio offset");
        T v;
        std::memcpy(&v,data.data()+pos,sizeof(v));
        return v;
    }
    void put(size_t pos,unsigned v){
        if(pos>size-4)throw std::invalid_argument("Studio field");
        std::memcpy(data.data()+pos,&v,4);
    }
    template<class T> void append(size_t pos,const std::vector<T>& v){
        data.resize((data.size()+3)&~size_t(3));
        if(data.size()>16000000)throw std::length_error("Studio buffer");
        put(pos,unsigned(data.size()));
        auto ptr=reinterpret_cast<const Byte*>(v.data());
        data.insert(data.end(),ptr,ptr+sizeof(T)*v.size());
    }
    void part(size_t base,float strength,bool refining=false,bool posed=false){
        unsigned count=get(base+80),groups=get(base+72),norms=get(base+92);
        if(!count || count>=2048 || !groups || groups>64 || !norms || norms>2048)return;
        std::vector<bspPoint> pos,n;
        std::vector<Byte> bone;
        for(unsigned i=0;i<count;i++){
            pos.push_back(get<bspPoint>(size_t(get(base+88))+12*i));
            bone.push_back(get<Byte>(size_t(get(base+84))+i));
        }
        for(unsigned i=0;i<norms;i++)n.push_back(get<bspPoint>(size_t(get(base+100))+12*i));
        size_t normalBones=get(base+96);
        if(normalBones>size || norms>size-normalBones)return;
        std::vector<std::vector<Face>> meshes(groups);
        std::unordered_map<unsigned,Edge> edges;
        size_t table=get(base+76),total=0;
        for(unsigned g=0;g<groups;g++){
            size_t cmd=get(table+20*g+4);
            for(;;){
                int len=get<short>(cmd);cmd+=2;
                if(!len)break;
                if(std::abs(len)<3 || std::abs(len)>2048)return;
                Corner a{},b{};
                for(int i=0;i<std::abs(len);i++,cmd+=8){
                    auto c=get<Corner>(cmd);
                    if(unsigned(c.v)>=count || unsigned(c.n)>=norms)return;
                    if(i>=2){
                        if(++total>4000)return;
                        Face f{a,b,c};
                        if(len>0 && i%2)std::swap(f[0],f[1]);
                        meshes[g].push_back(f);
                        auto face=unitVector(cross(pos[f[1].v]-pos[f[0].v],pos[c.v]-pos[f[0].v]));
                        for(int j=0;j<3;j++){
                            auto x=f[j],y=f[(j+1)%3];
                            auto& edge=edges[key(x.v,y.v)];
                            bool seam=bone[x.v]!=bone[y.v];
                            if(posed && seam){
                                if(!edge.uses)edge.group=int(g);
                                if(edge.group!=int(g))edge.group=-1;
                                if(edge.uses<2)edge.opposite[edge.uses]=f[(j+2)%3].v;
                            }
                            // Грани в разных системах координат сравним после скиннинга.
                            edge.add(x,y,posed && seam?bspPoint{0,0,1}:face,&n,data.data()+normalBones);
                        }
                    }
                    if(i==0)a=c;
                    if(i>=2 && len>0)a=b;
                    b=c;
                }
            }
        }
        if(!posed)roundRings(pos,bone,edges);
        unsigned boneCount=get(140);
        std::vector<Edge*> active;
        bool hasRing=false;
        // Разрешаем диагональ плоской пары только внутри плавной сетки.
        // У плоскости стола и изолированного скоса такого окружения нет.
        std::vector<unsigned> curved(count);
        for(const auto& item:edges){
            const auto& e=item.second;
            if(e.count==2 && !e.planar && bone[e.a.v]==bone[e.b.v]){
                ++curved[e.a.v];
                ++curved[e.b.v];
            }
        }
        // Контекст всей области помогает отличить рукав от края корпуса.
        std::array<rse::contour::Context,256> context{};
        if(!posed && !refining)for(const auto& entry:edges){
            const auto& e=entry.second;
            if(e.uses!=2 || bone[e.a.v]!=bone[e.b.v])continue;
            context[bone[e.a.v]].observe(e.count==2,e.planar,dot(n[e.a.n],n[e.b.n]));
        }
        for(auto& entry:edges){
            auto& edge=entry.second;
            auto a=edge.a,b=edge.b;
            if(posed){
                if(edge.group<0 || edge.count!=2 || edge.uses!=2 || boneCount>128 ||
                   bone[a.v]==bone[b.v] || bone[a.v]>=boneCount || bone[b.v]>=boneCount ||
                   bone[edge.opposite[0]]>=boneCount || bone[edge.opposite[1]]>=boneCount ||
                   data[normalBones+a.n]!=bone[a.v] || data[normalBones+b.n]!=bone[b.v])continue;
                if(pos.size()>=2048 || norms+active.size()>=2048 || total+2*(active.size()+1)>4000)break;
                edge.midpoint=short(pos.size());
                pos.push_back(pos[a.v]);
                bone.push_back(bone[a.v]);
                active.push_back(&edge);
                continue;
            }
            if(bone[a.v]!=bone[b.v])continue;
            auto area=regions[bone[a.v]];
            if(edge.uses!=2 || data[normalBones+a.n]!=bone[a.v] ||
               data[normalBones+b.n]!=bone[b.v])continue;
            auto delta=pos[b.v]-pos[a.v],dir=unitVector(delta);
            auto normal=unitVector(n[a.n]+n[b.n]);
            float left=-dot(dir,n[a.n]),right=dot(dir,n[b.n]);
            float alignment=std::abs(dot(normal,edge.face));
            float width=std::sqrt(dot(delta,delta));
            auto features=rse::contour::describe(left,right,dot(n[a.n],n[b.n]),alignment,width,
                                            curved[a.v],curved[b.v],edge.planar,context[bone[a.v]]);
#ifdef RSE_CONTOUR_DATASET
            if(bone[a.v]>=boneCount)continue;
            auto label=reinterpret_cast<const char*>(data.data()+get(144)+112u*bone[a.v]);
            sample(features,std::string_view(label,strnlen(label,32)));
            continue;
#else
            float organic=refining?0.f:rse::contour::score(features);
            if(!refining && !edge.planar){
                auto lift=contour(area,pos[a.v],pos[b.v],n[a.n],n[b.n]);
                if(dot(lift,lift)>dot(edge.bulge,edge.bulge))edge.bulge=lift;
            }
            if(dot(edge.bulge,edge.bulge)>0){
                if(pos.size()>=2048 || total+2*(pos.size()-count+1)>4000)break;
                hasRing=true;
                edge.midpoint=short(pos.size());
                pos.push_back((pos[a.v]+pos[b.v])*.5f+edge.bulge*strength);
                bone.push_back(bone[a.v]);
                continue;
            }
            if(edge.count!=2 || (refining && edge.planar))continue;
            if(edge.planar && (curved[a.v]<2 || curved[b.v]<2))continue;
            if(alignment<.76f)continue;
            // На неравномерной сетке нормаль имеет продольную составляющую.
            // Убираем её, чтобы середина не скользила вдоль текстуры.
            normal=unitVector(normal-dir*dot(normal,dir));
            bool supported=curved[a.v]>=2 && curved[b.v]>=2;
            bool accepted=rse::curve::studio(left,right,dot(n[a.n],n[b.n]),supported);
            if(!accepted && !(organic>1.4f && supported && !edge.planar))continue;
            if(organic<-2.f && !refining)continue;
            float offset=surfaceRise(left,right)*width;
            // Наращиваем только выпуклый участок. Ограничение по хорде
            // защищает узкие детали и исключает перенос исходных вершин.
            if(organic>0 && !edge.planar && left>.035f && right>.035f && offset>0){
                float mix=std::min(1.f,organic*.32f);
                float arc=std::min({.16f*width,.52f,.135f*(left+right)*width});
                offset+=mix*std::max(0.f,arc-offset);
            }
            if(edge.planar)offset*=.78f;
            if(area==Region::shoe && n[a.n].x>.85f && n[b.n].x>.85f)continue;
            if(area==Region::toe && n[a.n].y<-.85f && n[b.n].y<-.85f)continue;
            if(!(offset>.008f && offset<2.f))continue;
            if(pos.size()>=2048 || total+2*(pos.size()-count+1)>4000)break;
            edge.midpoint=short(pos.size());

            pos.push_back((pos[a.v]+pos[b.v])*.5f+normal*(strength*std::min(offset,.85f)));
            bone.push_back(bone[a.v]);
#endif
        }
        if(pos.size()==count)return;
        // Studio освещает нормали последовательно по материалам. Хром
        // вычисляет UV по нормали, поэтому копирование её с конца ребра
        // деформирует отражение на шлеме.
        std::vector<bspPoint> lighting;
        std::vector<Byte> bindings;
        std::vector<std::vector<short>> streams(groups);
        std::vector<unsigned> counts;
        size_t info=get(base+96);
        for(unsigned g=0;g<groups;g++){
            auto start=lighting.size();
            std::unordered_map<unsigned,short> remap;
            auto index=[&](unsigned id,bspPoint normal,Byte bind){
                auto it=remap.find(id);
                if(it!=remap.end())return it->second;
                auto result=short(lighting.size());
                remap.emplace(id,result);
                lighting.push_back(normal);
                bindings.push_back(bind);
                return result;
            };
            for(auto& f:meshes[g]){
                auto original=f;
                for(auto& c:f)c.n=index(c.n,n[c.n],get<Byte>(info+c.n));
                for(int j=0;j<3;j++){
                    auto& edge=edges.at(key(f[j].v,f[(j+1)%3].v));
                    if(edge.midpoint>=0){
                        auto a=original[j].n,b=original[(j+1)%3].n;
                        unsigned id=posed?norms+unsigned(edge.midpoint):norms+key(a,b);
                        edge.normal=index(id,unitVector(n[a]+n[b]),bone[edge.midpoint]);
                    }
                }
                if(lighting.size()>2048)return;
                emit(f,edges,streams[g]);
            }
            counts.push_back(unsigned(lighting.size()-start));

        }
        put(base+92,unsigned(lighting.size()));
        append(base+96,bindings);
        append(base+100,lighting);
        for(unsigned g=0;g<groups;g++){
            put(table+20*g+12,counts[g]);
            auto& commands=streams[g];

            put(table+20*g,unsigned(commands.size()/13));
            compact(commands);
            commands.push_back(0);
            append(table+20*g+4,commands);
        }
        put(base+80,unsigned(pos.size()));
        append(base+84,bone);
        append(base+88,pos);
        if(posed){
            auto& list=joints[base];
            for(const auto* e:active){
                auto a=e->a,b=e->b;
                auto l=e->opposite[0],r=e->opposite[1];
                list.push_back({pos[a.v],pos[b.v],n[a.n],n[b.n],{pos[l],pos[r]},
                    bone[a.v],bone[b.v],{bone[l],bone[r]},
                    get(base+88)+12u*unsigned(e->midpoint),get(base+100)+12u*unsigned(e->normal),strength,
                    regions[bone[a.v]],regions[bone[b.v]]});
            }
        }
        added+=unsigned(pos.size())-count;
        // Повторно делим только небольшие сетки с подтверждённой кривизной.
        if(!posed && !refining && (hasRing || pos.size()-count>=4) && pos.size()<(humanoid?768u:704u) && strength>.7f){
            size=data.size();
            part(base,strength,true);
        }
    }
public:
    /// Копирует валидный заголовок движка и возвращает число новых вершин.
    unsigned build(const Byte* src,unsigned length,float strength){
        added=0;
        joints.clear();
        size=length;
        data.assign(src,src+size);
        regions.fill(Region::generic);
        BipedCheck rig;
        unsigned bones=get(140);
        size_t table=get(144);
        if(bones>128 || table>length || 112u*bones>length-table)return 0;
        for(unsigned i=0;i<bones;++i){
            auto name=reinterpret_cast<const char*>(src+table+112*i);
            std::string_view label(name,strnlen(name,32));
            regions[i]=region(label);
            rig.observe(label,get<float>(table+112*i+64));
        }
        humanoid=rig.humanoid();
        if(!humanoid)regions.fill(Region::generic);
        unsigned groups=get(204);
        if(groups>32)return 0;
        for(unsigned i=0;i<groups;i++){
            size_t group=size_t(get(208))+76*i;
            auto models=get(group+64);
            if(models>64)return 0;
            for(unsigned j=0;j<models;j++){
                size_t base=size_t(get(group+72))+112*j;
                part(base,strength);
                if(get(140)>1){
                    size=data.size();
                    part(base,strength,false,true);
                }
            }
        }
        put(72,unsigned(data.size()));
        return added;
    }
    /// Обновляет активную часть модели и возвращает число изогнутых рёбер.
    unsigned pose(const void* partPtr,const Matrix* bones){
        if(!partPtr || !bones || joints.empty())return 0;
        auto offset=[&](const void* ptr){return reinterpret_cast<uintptr_t>(ptr)-reinterpret_cast<uintptr_t>(data.data());};
        auto base=offset(partPtr);
        if(base>=data.size()){
            const void* nested{};
            std::memcpy(&nested,partPtr,sizeof(nested));
            base=offset(nested);
        }
        auto it=joints.find(base);
        if(it==joints.end())return 0;
        unsigned curved=0;
        for(auto& edge:it->second){
            bspPoint point,normal;
            if(edge.evaluate(bones,point,normal)>.001f)++curved;
            std::memcpy(data.data()+edge.vertex,&point,sizeof(point));
            std::memcpy(data.data()+edge.normalOffset,&normal,sizeof(normal));
        }
        return curved;
    }
    /// Учитывает буферы перестроенной сетки и таблицы стыков в бюджете карты.
    size_t storage()const{
        size_t bytesUsed=data.capacity();
        for(const auto& entry:joints)bytesUsed+=entry.second.capacity()*sizeof(JointEdge);
        return bytesUsed;
    }
    Byte* bytes(){return data.data();}
};
}
