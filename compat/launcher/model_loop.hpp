/**
 * Ограниченное подразделение Loop для замкнутых поверхностей персонажей.
 * Рёбра связываются по траекториям из model_tessellation. Каждая сторона
 * шва получает свою UV-координату при общей геометрической позиции.
 */
#pragma once
#include "model_math.hpp"
#include <map>
#include <set>

namespace rse::mesh::loop {
namespace {
using Pair=std::pair<unsigned,unsigned>;
struct Link {
    std::vector<unsigned> opposite;
    int balance{};
};

Vec rounded(Vec p) {
    auto q=[](float f){return std::round(f*64.f)/64.f;};
    return {q(p.x),q(p.y),q(p.z)};
}

// Отклонение ограничено длиной кратчайшего ребра в кольце. Это защищает
// мелкие детали, в том числе губы, при сильно неравномерной триангуляции.
Vec relax(const std::vector<Vertex>& pose,unsigned i,const std::set<unsigned>& ring,float weight) {
    const auto p=pose[i].point;
    float reach=.29f;
    Vec sum{};
    for(auto neighbor:ring) {
        auto delta=pose[neighbor].point-p;
        reach=std::min(reach,length(delta)*.24f);
        sum=sum+delta;
    }
    const float beta=ring.size()==3?.1875f:.375f/float(ring.size());
    return rounded(p+sum*std::min(beta*weight,reach/std::max(1e-8f,length(sum))));
}

bool aligned(Vec old,Vec now) {
    float d=dot(old,now);
    return d>.055f*dot(old,old) && d>.46f*length(old)*length(now);
}

void smoothNormals(const Model& model,const std::vector<unsigned>& group,std::vector<Vertex>& pose) {
    std::vector<Vec> sums(pose.size());
    for(const auto& f:model.faces) {
        auto normal=unit(area(f,pose));
        for(auto c:f) sums[group[c.vertex]]=sums[group[c.vertex]]+normal;
    }
    for(unsigned i=0;i<pose.size();++i) {
        Vec n=unit(sums[group[i]]);
        Vec& old=pose[i].normal;
        if(dot(n,old)<0) n=n*(-1.f);
        if(dot(n,old)>.55f) old=unit(n*.65f+old*.35f);
    }
}
}

/// Разбивает замкнутую сетку без изменения исходника при отказе.
/// Внешние границы, неманифолдные рёбра и превышения лимитов передаёт
/// адаптивному алгоритму. Все позы используют одинаковую силу коррекции.
inline bool subdivide(Model& model,std::vector<unsigned> group) {
    const auto size=model.uv.size();
    if(model.faces.size()<32 || model.faces.size()*4>=2000) return false;
    std::map<Pair,Link> topology;
    std::map<Pair,unsigned> mid;
    std::vector<std::set<unsigned>> rings(size);
    for(const auto& f:model.faces) for(unsigned j=0;j<3;++j) {
        unsigned u=f[j].vertex,v=f[(j+1)%3].vertex,r=f[(j+2)%3].vertex;
        check(u<size && v<size && r<size);
        auto a=group[u],b=group[v];
        if(a==b) return false;
        auto& link=topology[std::minmax(a,b)];
        link.opposite.push_back(group[r]);
        link.balance+=a<b?1:-1;
        rings[a].insert(b);
        rings[b].insert(a);
        mid.emplace(std::minmax(u,v),0);
    }
    if(size+mid.size()>=1000) return false;
    for(const auto& entry:topology)
        if(entry.second.balance || entry.second.opposite.size()!=2) return false;
    for(auto i:group) if(rings[i].size()<3) return false;

    Model out;
    out.uv=model.uv;
    std::map<Pair,unsigned> common;
    for(auto& [edge,index]:mid) {
        auto [a,b]=edge;
        index=unsigned(out.uv.size());
        auto u=model.uv[a],v=model.uv[b];
        out.uv.push_back({(u[0]+v[0])*.5f,(u[1]+v[1])*.5f});
        group.push_back(common.emplace(std::minmax(group[a],group[b]),index).first->second);
    }
    for(const auto& f:model.faces) {
        Face inner;
        for(unsigned i=0;i<3;++i) {
            auto m=mid.at(std::minmax(f[i].vertex,f[(i+1)%3].vertex));
            inner[i]={m,m};
        }
        for(unsigned i=0;i<3;++i) out.faces.push_back({f[i],inner[i],inner[(i+2)%3]});
        out.faces.push_back(inner);
    }
    for(float weight:{.76f,.48f,.24f}) {
        out.poses.clear();
        bool valid=true;
        for(const auto& pose:model.poses) {
            auto& dst=out.poses.emplace_back(pose);
            dst.resize(out.uv.size());
            for(unsigned i=0;i<size;++i) dst[i].point=relax(pose,group[i],rings[group[i]],weight);
            for(const auto& [edge,index]:mid) {
                auto [a,b]=edge;
                auto& opp=topology.at(std::minmax(group[a],group[b])).opposite;
                const Vec base=(pose[a].point+pose[b].point)*.5f;
                Vec shift=(pose[opp[0]].point+pose[opp[1]].point-base*2.f)*(.125f*weight);
                const float reach=std::min(.3f,.20f*length(pose[a].point-pose[b].point));
                auto n=pose[a].normal+pose[b].normal;
                dst[index]={rounded(base+shift*std::min(1.f,reach/std::max(1e-8f,length(shift)))),
                            length(n)>.01f?unit(n):pose[a].normal};
            }
            for(size_t i=0;i<out.faces.size();++i) {
                if(!aligned(area(model.faces[i/4],pose),area(out.faces[i],dst))) {
                    valid=false;
                    break;
                }
            }
            if(!valid) break;
            smoothNormals(out,group,dst);
        }
        if(valid) {
            model=std::move(out);
            return true;
        }
    }
    return false;
}
}
