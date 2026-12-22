/**
 * Общее разбиение анимированных сеток. Один набор рёбер выбирается для всех
 * поз и обоих форматов. Открытые границы, острые углы и UV-швы сохраняются.
 */
#include "model_math.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace rse::mesh {
namespace {
struct Side { unsigned face,slot; };
struct Edge {
    Side first,second;
    unsigned a,b;
    float score;
};
bool orientation(const Face& face,Side side,const std::vector<Vertex>& pose,Vec mid) {
    auto a=pose[face[side.slot].vertex].point,b=pose[face[(side.slot+1)%3].vertex].point;
    auto c=pose[face[(side.slot+2)%3].vertex].point;
    auto old=cross(b-a,c-a);
    float threshold=.12f*dot(old,old);
    return dot(cross(mid-a,c-a),old)>threshold && dot(cross(b-mid,c-mid),old)>threshold;
}

std::vector<Edge> classify(const Model& model,std::vector<bool>& interior) {
    std::map<std::pair<unsigned,unsigned>,std::vector<Side>> topology;
    for(unsigned i=0;i<model.faces.size();++i) for(unsigned j=0;j<3;++j) {
        const auto& f=model.faces[i];
        auto a=f[j].vertex,b=f[(j+1)%3].vertex;
        check(a<interior.size() && b<interior.size() && f[j].uv<model.uv.size());
        topology[std::minmax(a,b)].push_back({i,j});
    }
    std::vector<Edge> result;
    for(const auto& [ends,sides]:topology) {
        auto [a,b]=ends;
        bool smooth=sides.size()==2 && a!=b;
        if(smooth) {
            auto [i,j]=sides[0];
            auto [k,m]=sides[1];
            const auto& f=model.faces[i];
            const auto& g=model.faces[k];
            smooth=i!=k && f[j].vertex==g[(m+1)%3].vertex &&
                   f[j].uv==g[(m+1)%3].uv && f[(j+1)%3].uv==g[m].uv;
            float score=0;
            for(const auto& pose:model.poses) {
                if(!smooth) break;
                auto x=area(f,pose),y=area(g,pose);
                smooth=dot(x,y)>.60f*length(x)*length(y) && dot(pose[a].normal,pose[b].normal)>=.08f;
                score+=std::abs(dot(pose[b].point-pose[a].point,pose[a].normal-pose[b].normal));
            }
            if(smooth && score>=.12f*float(model.poses.size()))
                result.push_back({sides[0],sides[1],a,b,score});
        }
        if(!smooth) interior[a]=interior[b]=false;
    }
    std::stable_sort(result.begin(),result.end(),[](auto& a,auto& b){return a.score>b.score;});
    return result;
}

void adjustNormals(Model& model,const std::vector<bool>& interior) {
    for(auto& pose:model.poses) {
        std::vector<Vec> sum(pose.size());
        for(const auto& f:model.faces) {
            // Веер мелких граней вокруг глаз и рта не должен получать
            // направление одной крупной грани соседней щеки.
            const auto face=area(f,pose);
            const auto magnitude=length(face);
            if(magnitude<1e-8f) continue;
            const auto normal=face*(1.f/magnitude);
            for(unsigned j=0;j<3;++j) {
                const auto index=f[j].vertex;
                if(!interior[index]) continue;
                const auto center=pose[index].point;
                const auto u=pose[f[(j+1)%3].vertex].point-center;
                const auto v=pose[f[(j+2)%3].vertex].point-center;
                const float angle=std::atan2(magnitude,dot(u,v));
                sum[index]=sum[index]+normal*angle;
            }
        }
        for(unsigned i=0;i<pose.size();++i) if(interior[i]) {
            auto n=unit(sum[i]);
            auto& original=pose[i].normal;
            float alignment=dot(original,n);
            if(alignment<0) n=n*(-1.f);
            float w=.35f*std::clamp((std::abs(alignment)-.68f)/.18f,0.f,1.f);
            if(w>0) original=unit(original+(n-original)*w);
        }
    }
}
}

bool refine(Model& model,size_t budget) {
    if(!budget || model.poses.empty()) return false;
    std::vector<bool> interior(model.poses.front().size(),true);
    auto candidates=classify(model,interior);
    if(candidates.empty()) return false;
    adjustNormals(model,interior);
    std::vector<bool> used(model.faces.size());
    size_t added=0;
    for(auto edge:candidates) {
        if(used[edge.first.face] || used[edge.second.face]) continue;
        bool safe=true;
        for(const auto& pose:model.poses) {
            auto mid=midpoint(pose[edge.a],pose[edge.b]);
            for(auto s:{edge.first,edge.second})
                if(!orientation(model.faces[s.face],s,pose,mid.point)) safe=false;
            if(!safe) break;
        }
        if(!safe) continue;
        auto [i,j]=edge.first;
        auto a=model.uv[model.faces[i][j].uv],b=model.uv[model.faces[i][(j+1)%3].uv];
        Corner middle{unsigned(model.poses.front().size()),unsigned(model.uv.size())};
        model.uv.push_back({(a[0]+b[0])*.5f,(a[1]+b[1])*.5f});
        for(auto& pose:model.poses) pose.push_back(midpoint(pose[edge.a],pose[edge.b]));
        for(auto [face,slot]:{edge.first,edge.second}) {
            auto f=model.faces[face];
            model.faces[face]={f[slot],middle,f[(slot+2)%3]};
            model.faces.push_back({middle,f[(slot+1)%3],f[(slot+2)%3]});
            used[face]=true;
        }
        if(++added==budget) break;
    }
    return added!=0;
}

bool validPose(const Model& model,size_t pose,std::span<const Vec> decoded) {
    for(const auto& f:model.faces) {
        auto a=decoded[f[0].vertex];
        auto original=area(f,model.poses[pose]);
        auto quantized=cross(decoded[f[1].vertex]-a,decoded[f[2].vertex]-a);
        if(dot(quantized,original)<.1f*dot(original,original)) return false;
    }
    return true;
}
}
