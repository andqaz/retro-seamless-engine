/**
 * Плотное согласованное разбиение скелетной сетки. Каждое новое ребро
 * использует одну общую точку. Дочерние грани наследуют исходный материал.
 * Применяется только к совместимым рёбрам, выбранным в smooth.cpp.
 */
#include "skin.hpp"

namespace rse::skin {
namespace {
using Cuts=std::array<unsigned,3>;
struct Children {
    std::array<Tri,4> faces{};
    unsigned count{};
    void add(unsigned a,unsigned b,unsigned c) {faces[count++]={a,b,c};}
};
Children split(Tri f,Cuts m) {
    Children result;
    const unsigned count=(m[0]!=0)+(m[1]!=0)+(m[2]!=0);
    if(!count)result.add(f[0],f[1],f[2]);
    else if(count==3) {
        for(unsigned i=0;i<3;++i)result.add(f[i],m[i],m[(i+2)%3]);
        result.add(m[0],m[1],m[2]);
    } else {
        unsigned k=0;
        while(!m[k] || (count==2 && !m[(k+1)%3]))++k;
        unsigned a=f[k],b=f[(k+1)%3],c=f[(k+2)%3],ab=m[k],bc=m[(k+1)%3];
        result.add(a,ab,c);
        if(count==1)result.add(ab,b,c);
        else {
            result.add(ab,b,bc);
            result.add(ab,bc,c);
        }
    }
    return result;
}
Vec area(Tri f,const std::vector<Vec>& v) {
    return cross(v[f[1]]-v[f[0]],v[f[2]]-v[f[0]]);
}
bool valid(const Children& group,Vec original,const std::vector<Vec>& points) {
    for(unsigned i=0;i<group.count;++i) {
        auto n=area(group.faces[i],points);
        if(!(dot(n,original)>.08f*dot(original,original) &&
             dot(n,original)>.70f*length(n)*length(original)))return false;
    }
    return true;
}
}

void refine(const Surface& src,Result& out,const std::vector<SplitEdge>& candidates,size_t budget) {
    auto& dst=out.mesh;
    std::vector<Cuts> cuts(src.faces.size());
    for(auto& item:candidates) {
        if(out.edges.size()>=budget)break;
        const auto [a,b]=item.edge;
        const unsigned index=unsigned(dst.points.size());
        const Vec center=(dst.points[a]+dst.points[b])*.5f;
        auto& left=cuts[item.first.face][item.first.slot];
        auto& right=cuts[item.second.face][item.second.slot];
        left=right=index;
        bool accepted=false;
        // На узких гранях уменьшаем выпуклость одновременно с двух сторон шва.
        for(float weight:{1.f,.5f,.25f,0.f}) {
            dst.points.push_back(center+(item.point-center)*weight);
            accepted=true;
            for(auto side:{item.first,item.second}) {
                auto f=src.faces[side.face];
                if(!valid(split(f,cuts[side.face]),area(f,src.points),dst.points))accepted=false;
            }
            if(accepted)break;
            dst.points.pop_back();
        }
        if(!accepted){left=right=0;continue;}
        dst.weights.push_back(src.weights[a]);
        out.edges.push_back(item.edge);
    }
    for(unsigned i=0;i<src.faces.size();++i) {
        auto group=split(src.faces[i],cuts[i]);
        for(unsigned j=0;j<group.count;++j){
            dst.faces.push_back(group.faces[j]);
            out.parent.push_back(i);
        }
    }
}
}
