/**
 * Реконструкция изолированных листьев из трёх граней в сетке растения.
 * Сохраняет точку крепления и общую кость. Сначала создаёт нейтральное
 * разбиение, затем передаёт смещения в общую проверку поз и контактов.
 */
#include "object_profile.hpp"
#include <set>

namespace rse::skin {
bool prepareBlades(const Surface& source,size_t budget,Result& result,std::vector<Vec>& offsets){
    const auto& points=source.points;
    std::vector<std::vector<unsigned>> incident(points.size());
    for(unsigned i=0;i<source.faces.size();++i)
        for(auto v:source.faces[i])incident.at(v).push_back(i);
    std::vector<SplitEdge> cuts;
    std::map<unsigned,Vec> shifts;
    std::vector<Vec> bulges;
    std::set<unsigned> claimed;
    for(unsigned a=0;a<points.size();++a){
        if(claimed.contains(a) || incident[a].size()!=3 || cuts.size()+3>budget)continue;
        std::map<unsigned,std::vector<Side>> rim;
        for(unsigned i:incident[a]){
            auto f=source.faces[i];
            for(unsigned j=0;j<3;++j){
                auto b=f[j],c=f[(j+1)%3];
                if(b==a || c==a)rim[b==a?c:b].push_back({i,j});
            }
        }
        if(rim.size()!=3)continue;
        bool separate=true;
        Vec center{};
        for(const auto& [b,sides]:rim){
            separate&=sides.size()==2 && incident[b].size()<=3 && source.weights[b]==source.weights[a];
            center=center+points[b]*(1.f/3);
        }
        for(const auto& [b,sides]:rim)
            for(unsigned i:incident[b])for(unsigned j:source.faces[i])
                if(j!=a && !rim.contains(j))separate=false;
        if(!separate)continue;
        Vec axis=center-points[a];
        float span=length(axis),width=0;
        for(const auto& [b,sides]:rim)width=std::max(width,length(points[b]-center));
        if(span<1.25f*width || width<1.e-4f)continue;
        claimed.insert(a);
        for(const auto& [b,sides]:rim){
            claimed.insert(b);
            Vec radial=points[b]-center;
            cuts.push_back({std::minmax(a,b),sides[0],sides[1],(points[a]+points[b])*.5f,1.f});
            shifts[b]=radial*(-.82f)+axis*.08f;
            bulges.push_back(radial*.32f);
        }
    }
    if(cuts.empty())return false;
    Result split;
    split.mesh.points=source.points;
    split.mesh.weights=source.weights;
    refine(source,split,cuts,cuts.size());
    if(split.edges.size()!=cuts.size())return false;
    offsets.resize(split.mesh.points.size());
    for(auto [index,d]:shifts)offsets[index]=d;
    for(size_t i=0;i<bulges.size();++i)offsets[points.size()+i]=bulges[i];
    result=std::move(split);
    return true;
}
}
