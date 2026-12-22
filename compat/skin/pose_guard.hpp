/**
 * Ограничение уточнённой формы по контактам в анимации.
 * Получает сетки с одинаковыми индексами до и после коррекции кривизны.
 * Не меняет координаты текстур и привязки вершин к скелету.
 */
#pragma once
#include "studio_pose.hpp"
#include "contacts.hpp"

namespace rse::skin {
/// Возвращает вершины новых пересечений к исходному положению во всех позах.
/// Если откат не сошёлся, оставляет исходную геометрию всего участка.
inline void guardPoses(Surface& mesh,const std::vector<Vec>& original,const std::vector<StudioPose>& poses){
    check(original.size()==mesh.points.size() && mesh.weights.size()==original.size());
    auto transform=[&](const StudioPose& pose,const std::vector<Vec>& points){
        std::vector<Vec> world;
        world.reserve(points.size());
        for(size_t i=0;i<points.size();++i)
            world.push_back(pose.at(size_t(mesh.weights[i])).apply(points[i]));
        return world;
    };
    std::vector<Contacts> previous(poses.size());
    for(unsigned pass=0;pass<6;++pass){
        bool changed=false;
        for(size_t k=0;k<poses.size();++k){
            auto& baseline=previous[k];
            auto initial=transform(poses[k],original);
            if(!pass){
                baseline=intersections(mesh.faces,initial);
                std::sort(baseline.begin(),baseline.end());
            }
            auto current=transform(poses[k],mesh.points);
            for(auto pair:intersections(mesh.faces,current)){
                if(std::binary_search(baseline.begin(),baseline.end(),pair))continue;
                for(auto face:{pair.first,pair.second})for(unsigned i:mesh.faces[face]){
                    if(length(mesh.points[i]-original[i])==0)continue;
                    mesh.points[i]=original[i];
                    changed=true;
                }
            }
            // После частичного отката повторно проверяем ориентацию.
            for(auto f:mesh.faces){
                auto area=[&](const auto& points){
                    return cross(points[f[1]]-points[f[0]],points[f[2]]-points[f[0]]);
                };
                Vec a=area(initial),b=area(current);
                if(dot(a,b)>=.5f*dot(a,a) && dot(a,b)>=.85f*length(a)*length(b))continue;
                for(auto i:f)if(length(mesh.points[i]-original[i])>0){
                    mesh.points[i]=original[i];changed=true;
                }
            }
        }
        if(!changed)return;
    }
    mesh.points=original;
}
}
