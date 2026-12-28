/**
 * Упаковка треугольников Studio в полосы для сокращения вызовов OpenGL.
 * Объединяет только совпадающие вершины с общей нормалью и UV.
 */
#pragma once
#include "arc_surface.hpp"
#include <cstring>
namespace rse::arc {
/// Восстанавливает чередование обхода strip и сохраняет границы материалов.
inline void compact(std::vector<short>& stream){
    size_t count=stream.size()/13;
    std::vector<Face> faces(count);
    std::vector<bool> used(count);
    std::unordered_multimap<unsigned,size_t> links;
    for(size_t i=0;i<count;i++){
        auto& f=faces[i];
        std::memcpy(f.data(),stream.data()+13*i+1,sizeof(Face));
        for(size_t j=0;j<3;j++)links.emplace(key(f[j].v,f[(j+1)%3].v),3*i+j);
    }
    stream.clear();
    for(size_t i=0;i<count;i++){
        if(used[i])continue;
        std::vector<Corner> best;
        std::vector<size_t> selected;
        for(int j=0;j<3;j++){
            std::vector<size_t> path{i};
            used[i]=true;
            std::vector<Corner> strip{faces[i][j],faces[i][(j+1)%3],faces[i][(j+2)%3]};
            while(strip.size()<128){
                auto len=strip.size();
                auto a=strip[len-2],b=strip[len-1];
                if(len%2)std::swap(a,b);
                auto range=links.equal_range(key(a.v,b.v));
                for(auto it=range.first;it!=range.second;++it){
                    auto index=it->second/3,k=it->second%3;
                    auto& f=faces[index];
                    if(used[index] || std::memcmp(&a,&f[k],sizeof(a)) ||
                       std::memcmp(&b,&f[(k+1)%3],sizeof(b)))continue;
                    strip.push_back(f[(k+2)%3]);
                    used[index]=true;
                    path.push_back(index);
                    break;
                }
                if(len==strip.size())break;
            }
            for(auto index:path)used[index]=false;
            if(strip.size()>best.size()){best=strip;selected=path;}
        }
        for(auto index:selected)used[index]=true;
        stream.push_back(short(best.size()));
        for(auto v:best)stream.insert(stream.end(),{v.v,v.n,v.u,v.t});
    }
}
}
