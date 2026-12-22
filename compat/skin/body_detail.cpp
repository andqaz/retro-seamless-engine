/**
 * Адаптивное разбиение органической оболочки и восстановление рельефа.
 * Входные оси Studio Z вверх, лицо вдоль -Y. Учитывает силуэт в позе
 * привязки и кривизну, не использует имена ресурсов и номера костей.
 */
#include "body_detail.hpp"
#include "surface_fairing.hpp"
#include <cmath>
#include <limits>

namespace rse::skin {
namespace {
struct Bounds {
    Vec low{},high{};
    unsigned count{};
    float ceiling=std::numeric_limits<float>::max();
    void add(Vec p){
        if(!count++)low=high=p;
        low={std::min(p.x,low.x),std::min(p.y,low.y),std::min(p.z,low.z)};
        high={std::max(p.x,high.x),std::max(p.y,high.y),std::max(p.z,high.z)};
    }
    Vec center() const {return (high+low)*.5f;}
    bool head(const Profile& profile) const {
        Vec d=(high-low)*(1.f/profile.height);
        return count>=55 && center().z>profile.bottom+.856f*profile.height &&
               d.x>.068f && d.x<.17f && d.y>.08f && d.y<.2f && d.z>.075f && d.z<.17f;
    }
};
std::map<uint64_t,Bounds> regions(const Surface& mesh){
    std::map<uint64_t,Bounds> result;
    for(size_t i=0;i<mesh.points.size();++i)result[mesh.weights.at(i)].add(mesh.points[i]);
    return result;
}
float ramp(float x){return std::clamp(x,0.f,1.f);}
float bell(float x,float y){return std::exp(-x*x-y*y);}

// Непрерывное поле деформации на обеих половинах головы. Основание уха
// переходит в висок, выступающий обод окружает более плоскую середину.
Vec cranial(Vec p,const Bounds& box){
    Vec size=box.high-box.low, q=p-box.center();
    const float u=std::abs(q.x)/size.x,v=-q.y/size.y,z=q.z/size.z;
    const float side=ramp((u-.21f)*7.f);
    const float ceiling=std::min(.115f,(box.ceiling-box.center().z)/size.z);
    const float earCenter=std::min(-.11f,ceiling-.098f);
    const float a=(v+.11f-.12f*z)/.132f,b=(z-earCenter)/.163f;
    const float radius=std::sqrt(a*a+b*b);
    const float rim=bell((radius-.52f)/.32f,0);
    const float ear=side*(.185f*bell(a,b)+.031f*rim)*ramp((ceiling-z)*12.f);
    const float cheek=bell((u-.236f)/.126f,(z+.13f)/.135f);
    const float brow=bell((u-.174f)/.144f,(z-.026f)/.061f);
    const float front=ramp((v-.20f)*5.f);
    const float crown=ramp((z-.18f)*4.f);
    const float hair=crown*(.021f+.003f*std::cos(24*u+9*v));
    return {std::copysign(size.x*(ear+hair*u),q.x),
            -size.y*(front*(.027f*cheek+.021f*brow)+hair*v),size.z*hair};
}
}

bool uprightBody(const Surface& bind,const Profile& profile){
    if(profile.kind!=Kind::Human || profile.height<=1.e-5f)return false;
    float left=std::numeric_limits<float>::max(),right=-left;
    std::vector<float> heads;
    for(const auto& [bone,box]:regions(bind)){
        if(box.head(profile))heads.push_back(box.center().x);
        if(box.count<8 || box.high.z>profile.bottom+.14f*profile.height)continue;
        left=std::min(left,box.center().x);
        right=std::max(right,box.center().x);
    }
    for(float x:heads)if(x-left>.025f*profile.height && right-x>.025f*profile.height)return true;
    return false;
}

Result detailBody(const Surface& local,const StudioPose& rest,const Profile& profile,
                  size_t budget,std::vector<Vec>& corrections){
    if(!budget || profile.height<=1.e-5f)return {};
    Surface bind=local;
    for(size_t i=0;i<local.points.size();++i)
        bind.points[i]=rest.at(size_t(local.weights[i])).apply(local.points[i]);
    auto boxes=regions(bind);
    // Отдельные тонкие оболочки возле висков ограничивают верх уха.
    // Размечаем компоненты до разбиения, чтобы не принять дужку за кожу.
    std::vector<unsigned> root(bind.points.size());
    for(unsigned i=0;i<root.size();++i)root[i]=i;
    auto find=[&](unsigned i){
        while(root[i]!=i){root[i]=root[root[i]];i=root[i];}
        return i;
    };
    for(auto f:bind.faces)for(auto v:f)root[find(v)]=find(f[0]);
    std::map<unsigned,Bounds> components;
    for(unsigned i=0;i<root.size();++i)components[find(i)].add(bind.points[i]);
    for(unsigned i=0;i<root.size();++i){
        auto& box=boxes.at(bind.weights[i]);
        if(!box.head(profile))continue;
        const auto& component=components.at(find(i));
        Vec size=box.high-box.low,d=component.high-component.low;
        Vec q=component.center()-box.center();
        if(d.y>.28f*size.y && d.x<.19f*size.x && d.z<.2f*size.z &&
           std::abs(q.x)>.26f*size.x && std::abs(q.z)<.2f*size.z)
            box.ceiling=std::min(box.ceiling,component.low.z);
    }
    const auto normals=angleNormals(bind);
    std::map<Edge,std::vector<Side>> incidence;
    for(unsigned i=0;i<bind.faces.size();++i){
        auto f=bind.faces[i];
        for(unsigned j=0;j<3;++j)incidence[std::minmax(f[j],f[(j+1)%3])].push_back({i,j});
    }
    std::vector<SplitEdge> cuts;
    std::vector<bool> fixed(bind.points.size());
    for(const auto& [edge,sides]:incidence){
        const auto [i,j]=edge;
        if(sides.size()!=2 || bind.weights[i]!=bind.weights[j]){
            fixed[i]=fixed[j]=true;
            continue;
        }
        const Vec delta=bind.points[j]-bind.points[i];
        const float span=length(delta)/profile.height;
        const auto& box=boxes.at(bind.weights[i]);
        const float z=((bind.points[i].z+bind.points[j].z)*.5f-profile.bottom)/profile.height;
        const bool head=box.head(profile);
        if(head ? span<.005f : (span<.022f || z<.23f || z>.84f || box.count<12))continue;
        const float bend=1.f-std::clamp(dot(normals[i],normals[j]),-1.f,1.f);
        if(bend>1.25f)continue;
        const Vec mid=(local.points[i]+local.points[j])*.5f;
        cuts.push_back({edge,sides[0],sides[1],mid,span*(.3f+bend)});
    }
    if(cuts.empty())return {};
    std::stable_sort(cuts.begin(),cuts.end(),[](const auto& a,const auto& b){return a.gain>b.gain;});
    Result out;
    out.mesh.points=local.points;
    out.mesh.weights=local.weights;
    refine(local,out,cuts,std::min<size_t>(budget,470));
    corrections.assign(out.mesh.points.size(),Vec{});
    for(size_t k=0;k<out.mesh.points.size();++k){
        const auto id=out.mesh.weights[k];
        const auto& basis=rest.at(size_t(id));
        const auto& box=boxes.at(id);
        Vec offset{};
        if(k>=local.points.size()){
            // Кубическая дуга восстанавливает округлость рукавов и складок,
            // не раздвигая вершины исходных швов.
            const auto [i,j]=out.edges[k-local.points.size()];
            Vec d=bind.points[j]-bind.points[i];
            Vec n=unit(normals[i]+normals[j]);
            float h=dot(d,normals[j]-normals[i])*.125f;
            const float limit=std::min(length(d)*.12f,profile.height*.004f);
            offset=n*std::clamp(h,-limit,limit);
        }else if(fixed[k])continue;
        if(box.head(profile) && box.high.z-box.low.z<profile.height*.136f){
            Vec p=basis.apply(out.mesh.points[k]);
            Vec q=p-box.center();
            // У виска одно непрерывное поле для старых и новых вершин.
            // Сложение с независимой дугой на каждом ребре даёт шипы.
            float lateral=ramp((std::abs(q.x)/(box.high.x-box.low.x)-.28f)*10.f);
            offset=offset*(1.f-lateral)+cranial(p,box);
        }
        corrections[k]={dot(offset,basis.x),dot(offset,basis.y),dot(offset,basis.z)};
    }
    // На длинных узких треугольниках ограничиваем градиент поля по высоте,
    // а не по длине рёбер. Проекция делит поправку между тремя точками,
    // сохраняя сумму смещений. Жёсткие границы и разные кости неподвижны.
    for(unsigned iteration=0;iteration<14;++iteration){
        for(auto f:out.mesh.faces){
            const auto id=out.mesh.weights[f[0]];
            if(boxes.at(id).ceiling<std::numeric_limits<float>::max())continue;
            if(id!=out.mesh.weights[f[1]] || id!=out.mesh.weights[f[2]] || !boxes.at(id).head(profile))continue;
            for(unsigned k=0;k<3;++k){
                unsigned a=f[k],b=f[(k+1)%3],c=f[(k+2)%3];
                const auto& points=out.mesh.points;
                Vec axis=points[b]-points[a],v=points[c]-points[a];
                float t=ramp(dot(axis,v)/std::max(1.e-12f,dot(axis,axis)));
                const float bound=.46f*length(v-axis*t);
                Vec diff=corrections[c]-corrections[a]*(1-t)-corrections[b]*t;
                const float magnitude=length(diff);
                if(magnitude<=bound || magnitude<1.e-6f)continue;
                auto movable=[&](unsigned i){return i>=fixed.size() || !fixed[i];};
                float wa=movable(a)?1-t:0,wb=movable(b)?t:0,wc=movable(c)?1.f:0;
                float mass=wa*wa+wb*wb+wc;
                if(mass<.001f)continue;
                Vec d=diff*((1-bound/magnitude)/mass);
                corrections[a]=corrections[a]+d*wa;
                corrections[b]=corrections[b]+d*wb;
                corrections[c]=corrections[c]-d*wc;
            }
        }
    }
    return out;
}

void trimDetail(Surface& mesh,const std::vector<Vec>& original,const StudioPose& rest,const Profile& profile){
    std::vector<float> scales(original.size(),1.f);
    for(auto f:mesh.faces)for(unsigned j=0;j<3;++j){
        const unsigned a=f[j],b=f[(j+1)%3];
        const auto bone=mesh.weights[a];
        if(bone!=mesh.weights[b])continue;
        const auto& basis=rest.at(size_t(bone));
        if(basis.apply(original[a]).z<profile.bottom+.85f*profile.height)continue;
        Vec da=mesh.points[a]-original[a],db=mesh.points[b]-original[b];
        const float maximum=length(original[a]-original[b])*.23f;
        const float jump=length(da-db);
        if(jump<=maximum || jump<1.e-6f)continue;
        auto i=length(da)>length(db)?a:b;
        scales[i]=std::min(scales[i],maximum/jump);
    }
    for(size_t i=0;i<original.size();++i)
        if(scales[i]<1.f)mesh.points[i]=original[i]+(mesh.points[i]-original[i])*scales[i];
}
}
