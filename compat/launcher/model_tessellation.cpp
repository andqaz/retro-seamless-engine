/**
 * Согласованное разбиение ближних поверхностей MD3.
 * Сшивает только позиции с совпадающей траекторией, сохраняя независимые UV.
 * Топология постоянна во всех позах, включая швы и частично разбитые грани.
 */
#include "model_math.hpp"
#include "model_loop.hpp"
#include <map>

namespace rse::mesh {
namespace {
struct HalfEdge { unsigned face,slot,a,b; };
struct Patch {
    HalfEdge first,second;
    float priority;
    bool seam;
};
using Indices=std::array<unsigned,3>;
using Key=std::pair<unsigned,unsigned>;

// Совпадения в одной позе недостаточно: в следующей рука может отойти от тела.
std::vector<unsigned> weld(const Model& m) {
    std::vector<unsigned> group(m.uv.size());
    std::map<std::vector<float>,unsigned> tracks;
    for(unsigned i=0;i<group.size();++i) {
        std::vector<float> path;
        path.reserve(m.poses.size()*3);
        for(const auto& pose:m.poses) {
            auto p=pose[i].point;
            path.insert(path.end(),{p.x,p.y,p.z});
        }
        group[i]=tracks.emplace(std::move(path),i).first->second;
    }
    return group;
}

Vertex curve(const Patch& patch,const std::vector<Vertex>& pose) {
    auto a=pose[patch.first.a],b=pose[patch.first.b];
    if(patch.seam) {
        a.normal=unit(a.normal+pose[patch.second.b].normal);
        b.normal=unit(b.normal+pose[patch.second.a].normal);
    }
    auto mid=midpoint(a,b);
    // Одна и та же округлённая позиция на обеих сторонах шва.
    auto snap=[](float x){return std::round(x*64.f)/64.f;};
    mid.point={snap(mid.point.x),snap(mid.point.y),snap(mid.point.z)};
    return mid;
}

float rankPatch(const Model& m,const Patch& edge) {
    const auto& a=edge.first;
    const auto& b=edge.second;
    float score=0.f;
    for(const auto& pose:m.poses) {
        auto n=area(m.faces[a.face],pose),other=area(m.faces[b.face],pose);
        if(dot(n,other)<=.38f*length(n)*length(other)) return 0;
        if(dot(pose[a.a].normal,pose[a.b].normal)<.04f) return 0;
        if(edge.seam && (dot(pose[a.a].normal,pose[b.b].normal)<.65f ||
                         dot(pose[a.b].normal,pose[b.a].normal)<.65f)) return 0;
        auto center=(pose[a.a].point+pose[a.b].point)*.5f;
        const float bend=length(curve(edge,pose).point-center);
        score+=bend;
    }
    return score/float(m.poses.size());
}

std::vector<Patch> candidates(const Model& m) {
    auto group=weld(m);
    std::map<Key,std::vector<HalfEdge>> adjacent;
    for(unsigned i=0;i<m.faces.size();++i) for(unsigned j=0;j<3;++j) {
        auto a=m.faces[i][j].vertex,b=m.faces[i][(j+1)%3].vertex;
        check(a<group.size() && b<group.size());
        adjacent[std::minmax(group[a],group[b])].push_back({i,j,a,b});
    }
    std::vector<Patch> result;
    for(const auto& [key,list]:adjacent) {
        if(list.size()!=2 || key.first==key.second) continue;
        auto a=list[0],b=list[1];
        if(a.face==b.face || group[a.a]!=group[b.b]) continue;
        Patch edge{a,b,0.f,a.a!=b.b || a.b!=b.a};
        edge.priority=rankPatch(m,edge);
        if(edge.priority>=.013f) result.push_back(edge);
    }
    std::stable_sort(result.begin(),result.end(),[](auto& a,auto& b){return a.priority>b.priority;});
    return result;
}

// 0, 1, 2 или 3 разделённых ребра образуют соответственно 1, 2, 3 или 4
// грани. При полном разбиении соединяем середины без длинной диагонали.
template<class Emit> void split(const Face& f,Indices mid,Emit emit) {
    unsigned count=0;
    for(auto i:mid) count+=i!=0;
    if(!count) {emit(f);return;}
    auto vertex=[](unsigned i){return Corner{i,i};};
    if(count==3) {
        for(unsigned i=0;i<3;++i)
            emit(Face{f[i],vertex(mid[i]),vertex(mid[(i+2)%3])});
        emit(Face{vertex(mid[0]),vertex(mid[1]),vertex(mid[2])});
        return;
    }
    unsigned i=0;
    while(!mid[i] || mid[(i+2)%3]) ++i;
    auto a=f[i],b=f[(i+1)%3],c=f[(i+2)%3],d=vertex(mid[i]);
    emit(Face{a,d,c});
    if(count==1) emit(Face{d,b,c});
    else {
        auto e=vertex(mid[(i+1)%3]);
        emit(Face{d,b,e});
        emit(Face{d,e,c});
    }
}

bool safe(const Model& m,const Face& original,const Face& part) {
    for(const auto& pose:m.poses) {
        auto old=area(original,pose),next=area(part,pose);
        const auto projection=dot(old,next);
        if(projection<.075f*dot(old,old) || projection<.48f*length(old)*length(next)) return false;
    }
    return true;
}

unsigned addVertex(Model& m,const Patch& patch,HalfEdge edge) {
    const auto index=unsigned(m.uv.size());
    auto a=m.uv[edge.a],b=m.uv[edge.b];
    m.uv.push_back({(a[0]+b[0])*.5f,(a[1]+b[1])*.5f});
    for(auto& pose:m.poses) pose.push_back(curve(patch,pose));
    return index;
}
}

bool tessellate(Model& m,bool portrait) {
    if(m.poses.empty() || m.uv.size()>=999 || m.faces.size()>=1999) return false;
    for(const auto& pose:m.poses) check(pose.size()==m.uv.size());
    if(portrait && loop::subdivide(m,weld(m))) return true;
    const size_t original=m.uv.size();
    const size_t cap=std::min<size_t>((1999-m.faces.size())/2,
                                      portrait?m.faces.size()*3/2:m.faces.size()*3/4);
    std::vector<Indices> cuts(m.faces.size());
    size_t accepted=0;
    for(const auto& edge:candidates(m)) {
        if(accepted>=cap) break;
        size_t start=m.uv.size();
        if(start+1+edge.seam>999) continue;
        auto a=edge.first,b=edge.second;
        const auto mid=addVertex(m,edge,a);
        cuts[a.face][a.slot]=mid;
        cuts[b.face][b.slot]=edge.seam?addVertex(m,edge,b):mid;
        // Последующее деление соседнего ребра меняет диагональ. Проверяем
        // обе новые конфигурации до фиксации, иначе оставляем старые грани.
        bool valid=true;
        for(auto i:{a.face,b.face}) split(m.faces[i],cuts[i],[&](const Face& piece){
            if(valid) valid=safe(m,m.faces[i],piece);
        });
        if(valid) {++accepted;continue;}
        cuts[a.face][a.slot]=cuts[b.face][b.slot]=0;
        m.uv.resize(start);
        for(auto& pose:m.poses) pose.resize(start);
    }
    if(m.uv.size()==original) return false;
    std::vector<Face> faces;
    faces.reserve(m.faces.size()+2*accepted);
    for(unsigned i=0;i<m.faces.size();++i)
        split(m.faces[i],cuts[i],[&](const Face& part){faces.push_back(part);});
    m.faces=std::move(faces);
    return true;
}
}
