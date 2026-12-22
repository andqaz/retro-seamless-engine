/**
 * Распознавание круговых сечений по смежности, без имён моделей и привязки к осям.
 * Проверяет замыкание и шаг правильного многоугольника. Для боковых диагоналей
 * использует среднюю поправку двух соседних ободов той же кости.
 */
#include "skin.hpp"
#include <set>

namespace rse::skin {
namespace {
using Graph=std::vector<std::set<unsigned>>;
constexpr float tau=6.283185307f;
struct RingPoint {Vec radial;unsigned ring;};

std::vector<unsigned> trace(const Surface& s,const Graph& graph,unsigned a,unsigned b,unsigned c) {
    const auto& p=s.points;
    auto u=p[b]-p[a],v=p[c]-p[b];
    const float span=length(u);
    if(span<.0001f || std::abs(length(v)-span)>.07f*span)return {};
    float angle=std::acos(std::clamp(dot(unit(u),unit(v)),-1.f,1.f));
    if(angle<.19f || angle>1.33f)return {};
    int count=int(std::round(tau/angle));
    if(count<5 || count>32 || std::abs(angle-tau/count)>.06f)return {};
    Vec axis=unit(cross(u,v));
    float cs=std::cos(tau/count),sn=std::sin(tau/count);
    std::vector<unsigned> loop{a,b,c};
    for(int i=3;i<=count;++i) {
        auto last=loop.back();
        auto predicted=p[last]+v*cs+cross(axis,v)*sn;
        float best=.12f*span;
        unsigned next=last;
        for(auto k:graph[last]) {
            auto gap=length(p[k]-predicted);
            if(gap<best){best=gap;next=k;}
        }
        if(i==count)return next==a?loop:std::vector<unsigned>{};
        if(next<=a || std::find(loop.begin(),loop.end(),next)!=loop.end())return {};
        loop.push_back(next);
        v=p[next]-p[last];
    }
    return {};
}
}

static std::map<Edge,Vec> detectRings(const Surface& s) {
    Graph graph(s.points.size());
    for(auto f:s.faces)for(int j=0;j<3;++j) {
        auto a=f[j],b=f[(j+1)%3];
        if(a!=b && s.weights[a]==s.weights[b]){graph[a].insert(b);graph[b].insert(a);}
    }
    std::map<Edge,Vec> result;
    std::map<unsigned,RingPoint> known;
    unsigned id=0;
    for(unsigned a=0;a<graph.size();++a) {
        if(known.contains(a) || graph[a].size()>20)continue;
        // Если в вершине пересекаются поперечный обод и продольное
        // кольцо тора, первым восстанавливаем основной силуэт.
        std::vector<unsigned> neighbors(graph[a].begin(),graph[a].end());
        std::stable_sort(neighbors.begin(),neighbors.end(),[&](unsigned i,unsigned j){
            return length(s.points[i]-s.points[a])>length(s.points[j]-s.points[a]);
        });
        for(auto b:neighbors) {
            if(a>=b || known.contains(b) || graph[b].size()>20)continue;
            for(auto c:graph[b]) {
                if(c<=a || known.contains(c))continue;
                auto loop=trace(s,graph,a,b,c);
                if(loop.empty())continue;
                Vec center{};
                bool used=false;
                for(auto k:loop){center=center+s.points[k];used|=known.contains(k);}
                if(used)continue;
                center=center*(1.f/float(loop.size()));
                auto radius=length(s.points[a]-center);
                for(auto k:loop)if(std::abs(length(s.points[k]-center)-radius)>.045f*radius)used=true;
                if(used)continue;
                ++id;
                for(auto k:loop)known[k]={s.points[k]-center,id};
                break;
            }
            if(known.contains(a))break;
        }
    }
    for(auto [a,x]:known)for(auto b:graph[a]) {
        if(b<=a || !known.contains(b))continue;
        auto y=known.at(b);
        const auto left=unit(x.radial),right=unit(y.radial);
        const float cosine=dot(left,right);
        if(cosine<.24f || cosine>.9999f)continue;
        if(x.ring!=y.ring) {
            // У диагонали боковой панели есть продольная сторона с нулевым поворотом.
            bool panel=false;
            for(auto k:graph[a])if(known.contains(k) && graph[b].contains(k)) {
                auto z=known.at(k);
                if((z.ring==x.ring && dot(unit(z.radial),right)>.996f) ||
                   (z.ring==y.ring && dot(unit(z.radial),left)>.996f))panel=true;
            }
            if(!panel)continue;
        }
        auto mid=(s.points[a]+s.points[b])*.5f;
        const float rise=.5f*(length(x.radial)+length(y.radial))*(1.f-std::sqrt(.5f*(1+cosine)));
        result[{a,b}]=mid+unit(left+right)*rise;
    }
    return result;
}

std::map<Edge,Vec> roundEdges(const Surface& s) {
    // Движки часто дублируют вершины на границах UV и материалов.
    // Сводим их только при поиске окружности. Все атрибуты остаются раздельными.
    Surface joined;
    std::map<std::pair<uint64_t,std::array<float,3>>,unsigned> lookup;
    std::vector<unsigned> ids;
    for(size_t i=0;i<s.points.size();++i) {
        auto p=s.points[i];
        auto [item,fresh]=lookup.try_emplace({s.weights[i],{p.x,p.y,p.z}},unsigned(joined.points.size()));
        if(fresh){joined.points.push_back(p);joined.weights.push_back(s.weights[i]);}
        ids.push_back(item->second);
    }
    if(joined.points.size()==s.points.size())return detectRings(s);
    for(auto f:s.faces)joined.faces.push_back({ids[f[0]],ids[f[1]],ids[f[2]]});
    auto arcs=detectRings(joined);
    std::map<Edge,Vec> result;
    if(!arcs.empty())for(auto f:s.faces)for(int j=0;j<3;++j) {
        auto a=f[j],b=f[(j+1)%3];
        auto it=arcs.find(std::minmax(ids[a],ids[b]));
        if(it!=arcs.end())result[std::minmax(a,b)]=it->second;
    }
    return result;
}
}