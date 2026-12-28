/**
 * Интерполяция общих рёбер Studio по нормалям и обученной модели дуги.
 * Хранит одну вершину на ребро, сохраняя отдельные UV для каждой стороны.
 */
#pragma once
#include "floor_shadow.hpp"
#include <unordered_map>

namespace rse::arc {
using bspPoint=rse::studio::bsp::Point;
struct Corner {short v,n,u,t;};
using Face=std::array<Corner,3>;
inline bspPoint unitVector(bspPoint v){return v*(1.f/std::sqrt(std::max(1.e-12f,dot(v,v))));}
inline unsigned key(short a,short b){return unsigned(std::min(a,b))*65536u+unsigned(std::max(a,b));}
struct Edge {
    bspPoint face{};
    Corner a{},b{};
    int count{},uses{};
    short opposite[2]{};
    int group=-1;
    bool planar{};
    bspPoint bulge{};
    short midpoint=-1,normal{};
    /// Допускает только две смежные грани с непрерывными нормалями.
    void add(Corner x,Corner y,bspPoint direction,const std::vector<bspPoint>* normals=nullptr,
             const unsigned char* owners=nullptr){
        ++uses;
        if(x.v>y.v)std::swap(x,y);
        if(++count==1){face=direction;a=x;b=y;return;}
        float cosine=dot(face,direction);
        planar=cosine>=.9998f;
        // Studio дублирует индексы на границах материалов. Сравниваем
        // направления только в системе координат одной и той же кости.
        auto smooth=[&](short u,short v){
            return u==v || (normals && owners && owners[u]==owners[v] &&
                            dot((*normals)[u],(*normals)[v])>.985f);
        };
        if(!smooth(a.n,x.n) || !smooth(b.n,y.n) || !(cosine>.54f))count=3;
    }
};
/// Предсказывает высоту дуги в долях хорды, исключая плоскости и острые стыки.
inline float rise(float left,float right){
    constexpr float weights[]={
#include "arc_weights.inc"
    };
    if(!(left>.035f && right>.035f && left<.68f && right<.68f && std::abs(left-right)<.31f))return 0;
    float value=0;
    for(int i=0;i<12;i++)value+=weights[i]*std::max(0.f,(left+right)*.5f-i/16.f);
    return std::min(.115f,value);
}
/// Возвращает прогиб на единицу длины. Для несимметричного выпуклого
/// ребра оценивает середину кубической кривой по касательным на концах.
inline float surfaceRise(float left,float right){
    float trained=rise(left,right);
    if(trained>0)return trained;
    float low=std::min(left,right),high=std::max(left,right);
    // Неравномерный шаг на выпуклом участке. При почти касательном
    // конце ограничиваем прогиб по более слабой из двух нормалей.
    if(!(low>.018f && high<.82f && low+high>.16f))return 0;
    float confidence=std::min(1.f,2.f*low/high);
    return std::min(.14f,.125f*(left+right)*confidence);
}
/// Делит одну грань по общим точкам без изменения направления обхода.
inline void emit(Face f,const std::unordered_map<unsigned,Edge>& edges,std::vector<short>& out){
    for(int i=0;i<3;i++){
        auto a=f[i],b=f[(i+1)%3],c=f[(i+2)%3];
        auto it=edges.find(key(a.v,b.v));
        if(it==edges.end() || it->second.midpoint<0)continue;
        Corner mid{it->second.midpoint,it->second.normal,short((a.u+b.u)/2),short((a.t+b.t)/2)};
        emit({a,mid,c},edges,out);
        emit({mid,b,c},edges,out);
        return;
    }
    out.push_back(3);
    for(auto v:f)out.insert(out.end(),{v.v,v.n,v.u,v.t});
}
}
