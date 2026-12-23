/**
 * Диффузный перенос света между неподвижными гранями BSP.
 * Три прохода через объёмную сетку выполняются при загрузке уровня.
 * Свет каждой переключаемой группы переносится отдельно от постоянного.
 */
#pragma once
#include "floor_shadow.hpp"
namespace rse::studio::bsp {
struct DiffuseFace {
    Point p,normal,albedo;
    float area;
    float gloss=0;
};

/// Собирает энергию на гранях и передаёт её видимым ячейкам перед гранью.
/// Ограничение суммы весов не даёт яркости расти в замкнутых помещениях.
template<class Field>
void diffuseTransport(Field& field,size_t& budget){
    if(field.surfaces.empty())return;
    struct Link {unsigned cell;float weight;Point direction;};
    struct Patch {unsigned cell;Point color;size_t first,last;Point normal;float gloss;};
    std::vector<Link> links;
    std::vector<Patch> patches;
    std::vector<float> total(field.energyGrid.size());
    constexpr size_t maxLinks=2200000;
    for(const auto& face:field.surfaces){
        Point source=face.p+face.normal*2.f;
        if(!field.visible(source,source))continue;
        Point grid=(face.p+face.normal*(field.cell*.55f)-field.origin)*(1.f/field.cell);
        int x=int(grid.x),y=int(grid.y),z=int(grid.z);
        if(x<0 || y<0 || z<0 || x>=field.nx || y>=field.ny || z>=field.nz)continue;
        unsigned index=(z*field.ny+y)*field.nx+x;
        float radius=std::clamp(std::sqrt(face.area)*2.1f,72.f,144.f);
        int r=int(radius/field.cell)+1;
        size_t first=links.size();
        for(int k=std::max(0,z-r);k<=std::min(field.nz-1,z+r);++k)
        for(int j=std::max(0,y-r);j<=std::min(field.ny-1,y+r);++j)
        for(int i=std::max(0,x-r);i<=std::min(field.nx-1,x+r);++i){
            unsigned dst=(k*field.ny+j)*field.nx+i;
            if(dst==index)continue;
            Point p=field.origin+Point{i+.5f,j+.5f,k+.5f}*field.cell;
            Point ray=p-source;
            float distance2=dot(ray,ray),depth=dot(ray,face.normal);
            if(depth<1.f || distance2>=radius*radius)continue;
            float fade=1-distance2/(radius*radius);
            float weight=fade*fade*depth/std::sqrt(distance2)*face.area/(3.14159f*distance2+face.area);
            if(weight<.004f || !field.visible(source,p))continue;
            if(links.size()>=maxLinks)return;
            links.push_back({dst,weight,ray*(1.f/std::sqrt(distance2))});
            total[dst]+=weight;
        }
        if(links.size()>first)patches.push_back({index,face.albedo,first,links.size(),face.normal,face.gloss});
    }
    for(auto& link:links)link.weight/=std::max(.40f,total[link.cell]);
    std::vector<Point> input(field.energyGrid.size()),output(input.size()),result(input.size());
    auto propagate=[&](){
        std::fill(result.begin(),result.end(),Point{});
        for(int bounce=0;bounce<3;++bounce){
            std::fill(output.begin(),output.end(),Point{});
            for(const auto& patch:patches){
                auto v=input[patch.cell],a=patch.color;
                Point light{v.x*a.x,v.y*a.y,v.z*a.z};
                // Убираем часть общей серой составляющей при цветном переносе.
                float common=std::min({light.x,light.y,light.z});
                float peak=std::max({light.x,light.y,light.z});
                float loss=common*.42f*(peak-common)/(.025f+peak);
                light=light-Point{loss,loss,loss};
                if(dot(light,light)<1.e-7f)continue;
                // Градиент каждой группы восстанавливается заново при каждом
                // переотражении, без зависимости от положения камеры.
                int cell=int(patch.cell),plane=field.nx*field.ny;
                auto slope=[&](int stride,int axis,int size){
                    if(axis<=0 || axis+1>=size)return 0.f;
                    return dot(input[cell+stride]-input[cell-stride],{.21f,.72f,.07f});
                };
                Point incoming{slope(1,cell%field.nx,field.nx),slope(field.nx,cell/field.nx%field.ny,field.ny),
                               slope(plane,cell/plane,field.nz)};
                float facing=dot(incoming,patch.normal);
                Point reflected=patch.normal*(2*facing)-incoming;
                float strength=std::sqrt(dot(incoming,incoming));
                reflected=reflected*(1.f/std::max(.0001f,strength));
                float gloss=patch.gloss*std::clamp(facing/(strength+.05f),0.f,1.f);
                for(size_t i=patch.first;i<patch.last;++i){
                    const auto& link=links[i];
                    float alignment=std::max(0.f,dot(reflected,link.direction));
                    float lobe=alignment*alignment;
                    // Даже у полированного металла следующий проход должен терять энергию.
                    float response=std::min(1.22f,1.f+gloss*(3.f*lobe*lobe-1.f));
                    output[link.cell]=output[link.cell]+light*(link.weight*response);
                }
            }
            for(size_t i=0;i<input.size();++i)result[i]=result[i]+output[i];
            input.swap(output);
        }
    };
    input=field.energyGrid;
    for(const auto& group:field.groups)if(group.active)
        for(const auto& s:group.samples)input[s.index]=input[s.index]-s.rgb;
    propagate();
    for(size_t i=0;i<result.size();++i)field.energyGrid[i]=field.energyGrid[i]+result[i];
    for(auto& group:field.groups){
        if(group.samples.empty())continue;
        std::fill(input.begin(),input.end(),Point{});
        for(const auto& s:group.samples)input[s.index]=input[s.index]+s.rgb;
        propagate();
        for(unsigned i=0;i<result.size();++i){
            auto v=result[i];
            if(dot(v,v)<1.e-6f)continue;
            if(!budget)return;
            --budget;
            group.samples.push_back({i,v});
            if(group.active)field.energyGrid[i]=field.energyGrid[i]+v;
        }
    }
}
}
