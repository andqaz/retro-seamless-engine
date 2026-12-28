/**
 * Сглаживание стыков Studio в текущей позе скелета.
 * MeshCopy хранит исходные точки, а клиент обновляет только добавленные
 * вершины и нормали перед отрисовкой активной части модели.
 */
#pragma once
#include "arc_regions.hpp"
#include "actor_shadow.hpp"

namespace rse::arc {
using Matrix=rse::studio::BoneMatrix;
/// Координаты и направления рёбер хранятся в локальных системах костей.
struct JointEdge {
    bspPoint a,b,na,nb,opposite[2];
    unsigned char first,second,other[2];
    unsigned vertex,normalOffset;
    float strength;
    Region start{},end{};

    /// Переводит вектор в базис кости с учётом масштаба её осей.
    static bspPoint local(const Matrix& m,bspPoint v){
        auto axis=[&](int i){
            bspPoint x{m.row[0][i],m.row[1][i],m.row[2][i]};
            return dot(v,x)/std::max(1.e-8f,dot(x,x));
        };
        return {axis(0),axis(1),axis(2)};
    }
    /// Вычисляет общую точку двух граней. При складке или вырождении
    /// оставляет линейную середину, чтобы не раскрывать шов при анимации.
    float evaluate(const Matrix* bones,bspPoint& point,bspPoint& normal)const{
        const auto& m=bones[first];
        const auto& n=bones[second];
        auto x=m.map(a),y=n.map(b),chord=y-x;
        auto left=unitVector(m.map(na)-m.position()),right=unitVector(n.map(nb)-n.position());
        auto avg=unitVector(left+right);
        point=a+local(m,chord)*.5f;
        normal=dot(left,right)>-.95f?unitVector(local(m,avg)):unitVector(na);
        float len=std::sqrt(dot(chord,chord));
        if(!(len>.01f))return 0;
        auto axis=chord*(1.f/len);
        auto u=cross(axis,bones[other[0]].map(opposite[0])-x);
        auto v=cross(bones[other[1]].map(opposite[1])-x,axis);
        float height=std::sqrt(std::min(dot(u,u),dot(v,v)));
        auto face=unitVector(u),next=unitVector(v);
        auto ramp=[](float x){return std::clamp(x,0.f,1.f);};
        float confidence=ramp((dot(face,next)-.38f)*3.f)*
            ramp((std::abs(dot(avg,face))-.5f)*4.f)*ramp((std::abs(dot(avg,next))-.5f)*4.f);
        float l=-dot(left,axis),r=dot(right,axis);
        // Плавное затухание вместо скачка на пороге угла при смене позы.
        float curvature=std::min(.125f*std::max(0.f,l+r),.45f*std::max(0.f,std::min(l,r)));
        float lift=std::min({len*curvature,height*.16f,.38f})*confidence*strength;
        bool toe=(start==Region::toe && end==Region::shoe) ||
                 (end==Region::toe && start==Region::shoe);
        bool hem=(start==Region::trousers && end==Region::shoe) ||
                 (end==Region::trousers && start==Region::shoe);
        if(hem){
            // Радиус ограничен высотой прилегающих треугольников,
            // чтобы при наклоне ступни манжета не заламывалась.
            float fabric=ramp((len-4.f)*.25f)*ramp((dot(left,right)-.35f)*2.f);
            lift=std::max(lift,std::min(.24f,height*.15f)*fabric*confidence*strength);
        }
        if(toe){
            float arc=std::max(0.f,l+r)*ramp((std::min(l,r)+.12f)*6.f);
            lift=std::max(lift,std::min({.16f*len*arc,height*.22f,.27f})*confidence*strength);
        }
        auto outward=unitVector(avg-axis*dot(avg,axis));
        if(toe){
            const auto& foot=start==Region::shoe?m:n;
            auto vertical=unitVector(foot.map({1,0,0})-foot.position());
            outward=outward-vertical*std::max(0.f,dot(outward,vertical));
        }
        point=point+local(m,outward)*lift;
        return lift;
    }
};
}
