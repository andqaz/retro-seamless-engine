/**
 * Адаптер GoldSrc Studio MDL v10. Разворачивает полосы и веера по материалам,
 * пересобирает индексы нормалей и дописывает новые секции в копию файла.
 * Никакие последовательности, внешние текстуры или кости не заменяются.
 */
#include "catalog.hpp"
#include "surface_fairing.hpp"
#include "pose_guard.hpp"
#include "object_profile.hpp"
#ifdef RSE_OBJECTS
#include <iostream>
#include "body_detail.hpp"
#endif

namespace rse::skin {
namespace {
struct Corner {uint16_t v,n;int16_t u,t;};
using Face=std::array<Corner,3>;
struct Material {size_t offset;unsigned first,last;};
struct Part {
    Surface surface;
    std::vector<Face> faces;
    std::vector<Material> groups;
};
unsigned at(View b,size_t field) {return read<unsigned>(b,field);}
Part parse(View b,size_t base,unsigned bones) {
    Part part;
    auto m=at(b,base+72),v=at(b,base+80),n=at(b,base+92);
    check(m<=256 && v<=2048 && n<=2048);
    for(unsigned i=0;i<v;++i) {
        auto bone=read<uint8_t>(b,size_t(at(b,base+84))+i);
        check(bone<bones);
        part.surface.weights.push_back(bone);
        part.surface.points.push_back(read<Vec>(b,size_t(at(b,base+88))+i*12));
    }
    for(unsigned i=0;i<m;++i) {
        size_t pos=size_t(at(b,base+76))+i*20,cmd=at(b,pos+4);
        Material mat{pos,unsigned(part.faces.size()),0};
        for(;;) {
            int count=read<int16_t>(b,cmd);
            cmd+=2;
            if(!count) break;
            check(std::abs(count)>=3 && std::abs(count)<=2048);
            std::vector<Corner> run;
            for(int j=0;j<std::abs(count);++j) {
                auto c=read<Corner>(b,cmd);
                cmd+=sizeof(Corner);
                check(c.v<v && c.n<n);
                run.push_back(c);
                if(j<2) continue;
                auto a=run[count<0?0:j-2],d=run[j-1];
                if(count>0 && j%2)std::swap(a,d);
                part.faces.push_back({a,d,c});
                part.surface.faces.push_back({a.v,d.v,c.v});
                check(part.faces.size()<=20000);
            }
        }
        mat.last=unsigned(part.faces.size());
        check(mat.last-mat.first==at(b,pos));
        part.groups.push_back(mat);
    }
    return part;
}
void align4(Bytes& b) {while(b.size()%4)b.push_back(0);}
void writePart(View b,Bytes& output,size_t base,const Part& part,const Result& r) {
    auto& mesh=r.mesh;
    const size_t nv=part.surface.points.size();
    std::vector<Vec> normals;
    Bytes bones;
    size_t i=0;
    for(auto group:part.groups) {
        auto start=normals.size();
        std::map<std::pair<unsigned,unsigned>,uint16_t> lookup;
        align4(output);
        field(output,group.offset+4,output.size());
        auto before=i;
        while(i<mesh.faces.size() && r.parent[i]<group.last) {
            const auto& f=part.faces.at(r.parent[i]);
            auto find=[&](unsigned v){
                for(auto c:f)if(c.v==v)return c;
                throw std::invalid_argument("Missing triangle corner");
            };
            append(output,int16_t(3));
            for(unsigned v:mesh.faces[i]) {
                auto [left,right]=v<nv?Edge{v,v}:r.edges.at(v-nv);
                auto a=find(left),d=find(right);
                auto key=std::minmax(a.n,d.n);
                std::pair<unsigned,unsigned> pair{key.first,key.second};
                if(!lookup.contains(pair)) {
                    auto normal=[&](unsigned j){return read<Vec>(b,size_t(at(b,base+100))+12*j);};
                    auto bone=[&](unsigned j){return read<uint8_t>(b,size_t(at(b,base+96))+j);};
                    check(normals.size()<2048);
                    lookup.emplace(pair,uint16_t(normals.size()));
                    Vec value=normal(a.n);
                    if(a.n!=d.n && bone(a.n)==bone(d.n))value=unit(value+normal(d.n));
                    normals.push_back(value);
                    bones.push_back(bone(a.n));
                }
                append(output,Corner{uint16_t(v),lookup.at(pair),int16_t((a.u+d.u)/2),int16_t((a.t+d.t)/2)});
            }
            ++i;
        }
        append(output,int16_t(0));
        field(output,group.offset,i-before);
        field(output,group.offset+12,normals.size()-start);
        field(output,group.offset+16,start);
    }
    check(i==mesh.faces.size() && i<=20000);
    align4(output);
    field(output,base+80,mesh.points.size());
    field(output,base+84,output.size());
    for(auto weight:mesh.weights)append(output,uint8_t(weight));
    align4(output);
    field(output,base+88,output.size());
    for(auto p:mesh.points)append(output,p);
    field(output,base+92,normals.size());
    field(output,base+96,output.size());
    extend(output,bones);
    align4(output);
    field(output,base+100,output.size());
    for(auto normal:normals)append(output,normal);
}

// Повторно уточняем только дуги небольших жёстких предметов. Крышки остаются
// плоскими, продольные линии не изгибаются. Перенос UV делаем по первой сетке.
void refineRims(Bytes& output,size_t base,unsigned bones,Result& first) {
    if(qualityLevel!=4 || bones!=1 || first.mesh.points.size()>512)return;
    auto arcs=roundEdges(first.mesh);
    if(arcs.empty())return;
    auto part=parse(output,base,bones);
    std::map<Edge,std::vector<Side>> sides;
    for(unsigned i=0;i<part.surface.faces.size();++i) {
        auto f=part.surface.faces[i];
        for(unsigned j=0;j<3;++j)sides[std::minmax(f[j],f[(j+1)%3])].push_back({i,j});
    }
    std::vector<SplitEdge> cuts;
    for(auto [e,p]:arcs) {
        auto& adjacent=sides.at(e);
        if(adjacent.size()>2)return;
        cuts.push_back({e,adjacent.front(),adjacent.back(),p,1});
    }
    if(cuts.size()+first.mesh.points.size()>2048 || 2*cuts.size()+at(output,base+92)>2048)return;
    Result next;
    next.mesh.points=part.surface.points;
    next.mesh.weights=part.surface.weights;
    refine(part.surface,next,cuts,cuts.size());
    if(next.edges.size()!=cuts.size() || next.mesh.faces.size()>20000)return;
    for(size_t i=0;i<cuts.size();++i)
        if(length(next.mesh.points[part.surface.points.size()+i]-cuts[i].point)>1e-5f)return;
    const Bytes previous=output;
    writePart(previous,output,base,part,next);
    for(auto& parent:next.parent)parent=first.parent.at(parent);
    next.moved+=first.moved+unsigned(cuts.size());
    next.edges.insert(next.edges.begin(),first.edges.begin(),first.edges.end());
    first=std::move(next);
}
#ifdef RSE_CURVATURE
// Применяем после последнего деления, когда таблицы углов и индексы
// нормалей уже окончательны. Нормали разных костей нельзя усреднять.
void finishSurface(Bytes& output,size_t base,unsigned bones,Result& result,const StudioPose& rest){
    auto& mesh=result.mesh;

    auto part=parse(output,base,bones);
    check(part.surface.faces==mesh.faces && part.surface.points.size()==mesh.points.size());
    const auto offset=at(output,base+88);
    for(size_t i=0;i<mesh.points.size();++i)
        put(output,offset+12*i,mesh.points[i]);
    // Переходы через суставы видны в позе привязки. Сначала совмещаем
    // координаты всех костей, потом возвращаем нормали в локальные оси.
    Surface bind=mesh;
    for(size_t i=0;i<bind.points.size();++i){
        bind.points[i]=rest.at(size_t(mesh.weights[i])).apply(mesh.points[i]);
        bind.weights[i]=0;
    }
    const auto target=angleNormals(bind);
    const auto count=at(output,base+92);
    const auto vectors=at(output,base+100);
    const auto indices=at(output,base+96);
    std::vector<Vec> sums(count);
    for(auto& f:part.faces)for(auto c:f){
        const auto& m=rest.at(read<uint8_t>(output,indices+c.n));
        Vec initial=read<Vec>(output,vectors+c.n*12);
        Vec direction=target[c.v];
        Vec n{dot(direction,m.x),dot(direction,m.y),dot(direction,m.z)};
        float agreement=dot(n,initial);
        if(std::abs(agreement)<.58f)continue;
        sums[c.n]=sums[c.n]+n*(agreement>0?1.f:-1.f);
    }
    for(unsigned i=0;i<count;++i){
        if(length(sums[i])<.001f)continue;
        const auto pos=vectors+12*i;
        Vec initial=read<Vec>(output,pos);
        Vec adjusted=unit(initial*.38f+unit(sums[i])*.62f);
        if(dot(initial,adjusted)>.85f)put(output,pos,adjusted);
    }
}

struct PreparedPart {
    size_t base,record;
    unsigned group,alternative;
    std::vector<Vec> original;
};
#ifdef RSE_OBJECTS
// Объединяем первые варианты всех частей в исходной позе до разбиения.
Profile objectProfile(View data,unsigned groups,unsigned bones,const StudioPose& pose){
    Surface whole;
    for(unsigned g=0;g<groups;++g){
        size_t p=size_t(at(data,208))+g*76;
        if(!at(data,p+64))continue;
        auto part=parse(data,at(data,p+72),bones);
        auto first=unsigned(whole.points.size());
        for(size_t i=0;i<part.surface.points.size();++i){
            auto weight=part.surface.weights[i];
            whole.weights.push_back(weight);
            whole.points.push_back(pose.at(size_t(weight)).apply(part.surface.points[i]));
        }
        for(auto f:part.surface.faces)whole.faces.push_back({first+f[0],first+f[1],first+f[2]});
    }
    auto profile=classifySurface(whole,bones);
#ifdef RSE_SCULPT
    if(profile.kind==Kind::Human && !uprightBody(whole,profile))profile.kind=Kind::Unknown;
#endif
    return profile;
}
#endif
// Сравниваем каждую альтернативу с остальными группами в базовом состоянии.
// Не накладываем взаимоисключающие варианты в одной позе.
enum class Pass { General, Organic, Regions, Detail };
void adjustParts(Report& report,std::vector<PreparedPart>& parts,const Profile& profile,const std::vector<StudioPose>& poses,Pass pass){
    if(parts.empty())return;
    // Ограничиваем стоимость проверки для патологически сложных сборок.
    size_t total=0;
    for(auto& piece:parts)total+=report.at(piece.record).after.mesh.faces.size();
    if(total>30000 || parts.size()>32)return;
    // Сменные части могут касаться на общей кости разными вершинами
    // (например, шея и воротник). Блокируем всю такую границу до деформации.
    std::map<uint64_t,unsigned> owners;
    if(pass==Pass::Regions)for(const auto& piece:parts){
        for(auto bone:report.at(piece.record).after.mesh.weights){
            auto [it,inserted]=owners.emplace(bone,piece.group);
            if(!inserted && it->second!=piece.group)it->second=~0u;
        }
    }
    // Для сглаживания через сустав сначала приводим кости к общей позе.
    // Обратно переводим только смещение, без округления исходных координат.
    if(pass!=Pass::Detail)for(auto& piece:parts){
        auto& mesh=report.at(piece.record).after.mesh;
        Surface bind=mesh;
        for(size_t i=0;i<mesh.points.size();++i){
            bind.points[i]=poses.front().at(size_t(mesh.weights[i])).apply(mesh.points[i]);
            if(pass!=Pass::Regions)bind.weights[i]=0;
        }
        auto original=bind.points;
        if(pass==Pass::Regions)adjustRegions(bind,profile);
        else if(pass==Pass::Organic)shapeOrganic(bind,profile);
        else fairSurface(bind);
        for(size_t i=0;i<mesh.points.size();++i){
            if(pass==Pass::Regions && owners.at(mesh.weights[i])==~0u)continue;
            Vec d=bind.points[i]-original[i];
            auto& basis=poses.front().at(size_t(mesh.weights[i]));
            mesh.points[i]=mesh.points[i]+Vec{dot(d,basis.x),dot(d,basis.y),dot(d,basis.z)};
        }
    }
    for(auto& candidate:parts){
        if(!candidate.alternative && &candidate!=&parts.front())continue;
        std::vector<std::pair<PreparedPart*,size_t>> offsets;
        Surface full;
        std::vector<Vec> before;
        for(auto& piece:parts){
            if(piece.alternative!=(piece.group==candidate.group?candidate.alternative:0u))continue;
            auto& mesh=report.at(piece.record).after.mesh;
            unsigned start=unsigned(full.points.size());
            offsets.emplace_back(&piece,start);
            full.points.insert(full.points.end(),mesh.points.begin(),mesh.points.end());
            full.weights.insert(full.weights.end(),mesh.weights.begin(),mesh.weights.end());
            before.insert(before.end(),piece.original.begin(),piece.original.end());
            for(auto f:mesh.faces)full.faces.push_back({start+f[0],start+f[1],start+f[2]});
        }
        if(full.faces.size()>12000){
            for(auto& piece:parts)report.at(piece.record).after.mesh.points=piece.original;
            return;
        }
        if(profile.kind==Kind::Plant || pass==Pass::Detail){
            // Сужение кончика существенно уменьшает площадь торца.
            // Проверяем каждый малый шаг, не ослабляя допуск переворота.
            auto goal=full.points;
            full.points=before;
            const unsigned steps=pass==Pass::Detail?3u:12u;
            for(unsigned step=1;step<=steps;++step){
                auto previous=full.points;
                for(size_t i=0;i<before.size();++i)
                    full.points[i]=before[i]+(goal[i]-before[i])*(float(step)/float(steps));
                guardPoses(full,previous,poses);
            }
#ifdef RSE_SCULPT
            if(pass==Pass::Detail){
                trimDetail(full,before,poses.front(),profile);
                guardPoses(full,before,poses);
            }
#endif
        }else guardPoses(full,before,poses);
        for(auto [piece,start]:offsets){
            auto& points=report.at(piece->record).after.mesh.points;
            std::copy_n(full.points.begin()+start,points.size(),points.begin());
        }
    }

}
#ifdef RSE_SCULPT
// Перенос углов развёртки выполняется между последовательными сетками.
// Для отчёта сохраняем происхождение граней относительно исходной модели.
void sculptParts(Report& report,std::vector<PreparedPart>& parts,const Profile& profile,
                 const std::vector<StudioPose>& poses,Bytes& out,unsigned bones){
    size_t detailBudget=0;
    for(auto& piece:parts)detailBudget+=report.at(piece.record).after.mesh.faces.size()+940;
    if(profile.kind==Kind::Human && !poses.empty() && parts.size()<=32 && detailBudget<=30000){
        for(auto& piece:parts){
            auto& first=report.at(piece.record).after;
            piece.original=first.mesh.points;
            const auto base=piece.base;
            const size_t room=std::min(2048-first.mesh.points.size(),size_t(2048-at(out,base+92))/2);
            std::vector<Vec> delta;
            auto next=detailBody(first.mesh,poses.front(),profile,room,delta);
            if(next.edges.empty() || next.mesh.faces.size()>20000)continue;
            const auto part=parse(out,base,bones);
            const Bytes previous=out;
            writePart(previous,out,base,part,next);
            piece.original=next.mesh.points;
#ifndef RSE_NEUTRAL
            for(size_t v=0;v<delta.size();++v)next.mesh.points[v]=next.mesh.points[v]+delta[v];
#endif
            for(auto& parent:next.parent)parent=first.parent.at(parent);
            next.edges.insert(next.edges.begin(),first.edges.begin(),first.edges.end());
            next.moved=first.moved;
            first=std::move(next);
        }
        adjustParts(report,parts,profile,poses,Pass::Detail);
    }
}
#endif
#endif

}

Bytes studio(View data,Report& report) {
    check(at(data,0)==0x54534449 && at(data,4)==10 && at(data,72)==data.size());
    auto bones=at(data,140),groups=at(data,204);
    check(bones>0 && bones<=128 && groups && groups<=32);
    // GoldSrc освобождает хвост с пикселями после загрузки текстур на GPU.
    // Геометрия должна находиться перед таблицей встроенных текстур.
    const size_t textures=at(data,180),tail=textures?at(data,184):data.size();
    check(textures<=256 && tail>=244 && tail+textures*80<=data.size());
    Bytes out(data.begin(),data.begin()+tail);
#ifdef RSE_CURVATURE
    std::vector<PreparedPart> parts;
    const auto poses=qualityLevel==4?studioPoses(data):std::vector<StudioPose>{};
    Profile profile;
#ifdef RSE_OBJECTS
    if(!poses.empty()){
        profile=objectProfile(data,groups,bones,poses.front());
        constexpr const char* names[]={"human","animal","plant","rigid","unknown"};
        std::cout<<"Profile "<<names[unsigned(profile.kind)]<<" "<<profile.confidence<<"\n";
    }
#endif
#endif
    for(unsigned g=0;g<groups;++g) {
        size_t p=size_t(at(data,208))+g*76;
        unsigned count=at(data,p+64);
        check(count<=32);
        for(unsigned i=0;i<count;++i) {
            size_t base=size_t(at(data,p+72))+112*i;
            auto part=parse(data,base,bones);
            if(part.faces.empty()) continue;
            auto room=std::min<size_t>(2048-part.surface.points.size(),(2048-at(data,base+92))/2);
            const size_t limit=qualityLevel==4?(20000-part.faces.size())/2:part.faces.size()/3;
            auto r=smooth(part.surface,std::min(room,limit));
#ifdef RSE_OBJECTS
            std::vector<Vec> bladeOffsets;
            if(profile.kind==Kind::Plant)prepareBlades(part.surface,std::min(room,limit),r,bladeOffsets);
#endif
            if(!r.moved && r.edges.empty()){
#ifdef RSE_CURVATURE
                // У малых сеток все рёбра могут пересекать границу костей.
                // Проверяем форму без разрезания и без перепаковки полос.
                if(qualityLevel==4 && !part.faces.empty()){
                    parts.push_back({base,report.size(),g,i,r.mesh.points});
                    report.push_back({std::move(part.surface),std::move(r),std::to_string(g)+"-"+std::to_string(i)});
                }
#endif
                continue;
            }
            writePart(data,out,base,part,r);
            refineRims(out,base,bones,r);
#ifdef RSE_CURVATURE
            if(qualityLevel==4){
                parts.push_back({base,report.size(),g,i,r.mesh.points});
#ifdef RSE_OBJECTS
                for(size_t v=0;v<bladeOffsets.size();++v)r.mesh.points[v]=r.mesh.points[v]+bladeOffsets[v];
#endif
            }
#endif
            report.push_back({std::move(part.surface),std::move(r),std::to_string(g)+"-"+std::to_string(i)});
        }
    }
#ifdef RSE_CURVATURE
    adjustParts(report,parts,profile,poses,Pass::General);
    if(profile.kind==Kind::Human || profile.kind==Kind::Animal){
        // Новая коррекция не должна возвращать устранённые пересечения.
        for(auto& piece:parts)piece.original=report.at(piece.record).after.mesh.points;
        adjustParts(report,parts,profile,poses,Pass::Organic);
        for(auto& piece:parts)piece.original=report.at(piece.record).after.mesh.points;
        adjustParts(report,parts,profile,poses,Pass::Regions);
    }
#ifdef RSE_SCULPT
    sculptParts(report,parts,profile,poses,out,bones);
#endif
    for(auto& piece:parts)finishSurface(out,piece.base,bones,report.at(piece.record).after,poses.front());
#endif
    if(textures) {
        size_t delta=out.size()-tail;
        extend(out,data.subspan(tail));
        for(auto key:{184u,188u,200u}) {
            const size_t original=at(data,key);
            if(original>=tail)field(out,key,original+delta);
        }
        for(size_t j=0;j<textures;++j) {
            auto key=tail+j*80+76;
            const size_t pixels=at(data,key);
            check(pixels>=tail && pixels<data.size());
            field(out,key+delta,pixels+delta);
        }
    }
    field(out,72,out.size());
    return out;
}
}
