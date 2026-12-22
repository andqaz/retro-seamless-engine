/**
 * Локальная коррекция формы после подразделения треугольников.
 * Фильтр чередует сглаживание и компенсацию усадки вдоль нормали.
 * Используется при подготовке ресурса, не добавляет работы на кадр.
 */
#include "surface_fairing.hpp"
#include "contacts.hpp"

namespace rse::skin {
namespace {
bool rigid(const Surface& mesh,Tri f){
    return mesh.weights[f[0]]==mesh.weights[f[1]] && mesh.weights[f[0]]==mesh.weights[f[2]];
}
Vec area(const std::vector<Vec>& points,Tri f){
    return cross(points[f[1]]-points[f[0]],points[f[2]]-points[f[0]]);
}
struct Link {Vec axis{}; unsigned count{};};
struct Neighborhood {
    std::vector<unsigned> adjacent;
    float shortest=1.e6f;
    bool locked=false;
};
}

std::vector<Vec> angleNormals(const Surface& mesh){
    std::vector<Vec> result(mesh.points.size());
    for(auto f:mesh.faces){
        if(!rigid(mesh,f))continue;
        const Vec direction=unit(area(mesh.points,f));
        for(int k=0;k<3;++k){
            const unsigned i=f[k];
            const Vec a=mesh.points[f[(k+1)%3]]-mesh.points[i];
            const Vec b=mesh.points[f[(k+2)%3]]-mesh.points[i];
            const float angle=std::atan2(length(cross(a,b)),dot(a,b));
            result[i]=result[i]+direction*angle;
        }
    }
    for(auto& n:result)n=unit(n);
    return result;
}

void fairSurface(Surface& mesh){
    std::vector<Neighborhood> ring(mesh.points.size());
    std::map<Edge,Link> links;
    const auto original=mesh.points;
    const auto field=angleNormals(mesh);
    std::vector<bool> plane(mesh.points.size());
    for(auto f:mesh.faces){
        const Vec n=unit(area(original,f));
        if(!rigid(mesh,f) || length(n)<.99f){
            for(unsigned i:f)ring[i].locked=true;
            continue;
        }
        for(int k=0;k<3;++k){
            unsigned a=f[k],b=f[(k+1)%3];
            auto& link=links[std::minmax(a,b)];
            if(!link.count)link.axis=n;
            else {
                // На скруглённом стыке нормали продолжают поворачиваться
                // вдоль ребра, на прямом жёстком канте оставляем исходную форму.
                const float turn=dot(n,link.axis);
                if(turn>.99995f)plane[a]=plane[b]=true;
                const bool curved=dot(field[a],field[b])<.994f;
                if(turn<-.12f || (turn<.42f && !curved))ring[a].locked=ring[b].locked=true;
            }
            ++link.count;
        }
    }
    for(auto& [edge,link]:links){
        const auto [a,b]=edge;
        if(link.count!=2){ring[a].locked=ring[b].locked=true;continue;}
        // Сохраняем излом на границе двух плоских панелей. Отдельный
        // треугольник на мягкой оболочке не образует такой кромки.
        if(plane[a] && plane[b] && dot(field[a],field[b])<.54f)
            ring[a].locked=ring[b].locked=true;
        float span=length(original[a]-original[b]);
        ring[a].shortest=std::min(ring[a].shortest,span);
        ring[b].shortest=std::min(ring[b].shortest,span);
        ring[a].adjacent.push_back(b);
        ring[b].adjacent.push_back(a);
    }
    // Переход к соседней кости движется относительно собственной системы
    // координат. Оставляем возле него защитную полосу без смещения.
    std::vector<bool> joint(original.size());
    for(auto f:mesh.faces)if(!rigid(mesh,f))for(auto i:f)joint[i]=true;
    for(auto f:mesh.faces)if(joint[f[0]] || joint[f[1]] || joint[f[2]])
        for(auto i:f)ring[i].locked=true;
    std::map<uint64_t,std::vector<Tri>> regions;
    for(auto f:mesh.faces)if(rigid(mesh,f))regions[mesh.weights[f[0]]].push_back(f);

    // На пересечениях независимых оболочек собственная кривизна не
    // описывает фактическую форму. Исключаем обе контактирующие грани.
    for(const auto& [weight,faces]:regions)
        for(auto [a,b]:intersections(faces,original))
            for(auto index:{a,b})for(auto i:faces[index])ring[i].locked=true;
    // Короткие рёбра задают локальный масштаб. Равный вес всех соседей
    // на вытянутых гранях иначе смещает край к длинной диагонали.
    for(float gain:{.68f,-.54f,.68f,-.54f,.68f,-.54f,.68f,-.54f}){
        auto next=mesh.points;
        auto normals=angleNormals(mesh);
        for(size_t i=0;i<ring.size();++i){
            const auto& r=ring[i];
            if(r.locked || r.adjacent.size()<3 || r.shortest<1.e-6f)continue;
            float mass=0,offset=0;
            for(unsigned j:r.adjacent){
                Vec d=mesh.points[j]-mesh.points[i];
                float weight=1.f/std::max(length(d),r.shortest*.5f);
                offset+=weight*dot(d,normals[i]);
                mass+=weight;
            }
            Vec delta=mesh.points[i]-original[i]+normals[i]*(gain*offset/mass);
            next[i]=original[i]+delta*std::min(1.f,.33f*r.shortest/std::max(1.e-8f,length(delta)));
        }
        mesh.points.swap(next);
    }
    bool changed;
    do{
        changed=false;
        for(auto f:mesh.faces){
            if(!rigid(mesh,f))continue;
            Vec a=area(original,f),b=area(mesh.points,f);
            if(dot(a,b)>.55f*dot(a,a) && dot(a,b)>.89f*length(a)*length(b))continue;
            for(unsigned i:f)if(length(mesh.points[i]-original[i])>0){
                mesh.points[i]=original[i];
                changed=true;
            }
        }
        for(const auto& [weight,faces]:regions)
            for(auto [a,b]:intersections(faces,mesh.points))
                for(auto index:{a,b})for(unsigned i:faces[index])
                    if(length(mesh.points[i]-original[i])>0){
                        mesh.points[i]=original[i];
                        changed=true;
                    }
    }while(changed);
}
}
