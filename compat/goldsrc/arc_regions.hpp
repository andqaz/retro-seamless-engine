/**
 * Правила формы конечностей для скелетов Biped в Studio.
 * Использует локальные оси кости и поперечное сечение, не зависит от имени
 * файла модели. Неопознанные части передаются обычному алгоритму MeshCopy.
 */
#pragma once
#include "arc_surface.hpp"
#include <string_view>
namespace rse::arc {
enum class Region : unsigned char { generic, sleeve, trousers, shoe, toe, upperSleeve };

/// Сопоставляет только известные цепочки Bip01 и Bip02. У них разные
/// обозначения верхней части руки и голени, но одинаковая продольная ось.
inline Region region(std::string_view name){
    if(name.size()<9 || (name.substr(0,6)!="Bip01 " && name.substr(0,6)!="Bip02 ") ||
       (name.substr(6,2)!="R " && name.substr(6,2)!="L "))return Region::generic;
    auto part=name.substr(8);
    if(part=="UpperArm" || part=="Arm1")return Region::upperSleeve;
    if(part=="Arm2" || part=="Forearm")return Region::sleeve;
    if(part=="Calf" || part=="Leg1" || part=="Thigh" || part=="Leg")return Region::trousers;
    if(part=="Foot")return Region::shoe;
    if(part=="Toe0")return Region::toe;
    return Region::generic;
}
/// Проверка масштаба и симметрии. Имена отдельных костей совпадают
/// у людей и четвероногих, поэтому требуется полный набор конечностей.
struct BipedCheck {
    unsigned feet{},hands{};
    void observe(std::string_view name,float offset){
        if(name.size()<9 || (name.substr(0,6)!="Bip01 " && name.substr(0,6)!="Bip02 "))return;
        unsigned side=name.substr(6,2)=="L "?1u:name.substr(6,2)=="R "?2u:0u;
        if(name.substr(8)=="Foot" && offset>10 && offset<26)feet|=side;
        if(name.substr(8)=="Hand" && offset>4 && offset<18)hands|=side;
    }
    bool humanoid()const{return feet==3 && hands==3;}
};
/// Прогиб поперечной дуги. Сохраняет длину конечности и высоту подошвы.
/// Отсекает внутренние диагонали, осевые рёбра и плоские участки.
inline bspPoint contour(Region kind,bspPoint a,bspPoint b,bspPoint na,bspPoint nb){
    if(kind==Region::generic)return {};
    bool shoe=kind==Region::shoe || kind==Region::toe;
    auto d=b-a;
    float length=std::sqrt(dot(d,d));
    if(length<.18f || length>12.f)return {};
    // В некоторых скелетах нижнее кольцо брюк закреплено на стопе.
    if(kind==Region::shoe && std::abs(d.x)<.08f && std::abs(a.x)<.7f &&
       dot(a,a)>3.f && dot(b,b)>3.f)shoe=false;
    if(shoe){
        // Для обуви берём кривизну только в горизонтальной плоскости.
        auto horizontal=[&](bspPoint v){return kind==Region::toe?bspPoint{v.x,0,v.z}:bspPoint{0,v.y,v.z};};
        auto line=horizontal(d);
        float width=std::sqrt(dot(line,line));
        if(width<.35f || width>4.6f || width<.6f*length)return {};
        auto dir=unitVector(line);
        auto l=horizontal(na),r=horizontal(nb);
        float angle=dot(r-l,dir);
        if(angle<.21f || dot(l,l)<.09f || dot(r,r)<.09f)return {};
        auto normal=l+r-dir*dot(l+r,dir);
        if(dot(normal,normal)<.36f)return {};
        return unitVector(normal)*std::min(.32f,.14f*angle*width);
    }
    // У проймы поперечное сечение открыто. Цилиндрическая поправка
    // раздувает шов со стороны груди. Оставляем там обычный расчёт по
    // нормалям и плавно возвращаем объём ниже плечевого сустава.
    float weight=kind==Region::upperSleeve?std::clamp((std::min(a.x,b.x)-3.5f)/3.f,0.f,1.f):1.f;
    a.x=b.x=0;
    float u=std::sqrt(dot(a,a)),v=std::sqrt(dot(b,b));
    if(std::min(u,v)<1.1f || std::max(u,v)>5.f || std::abs(u-v)>1.6f)return {};
    auto l=a*(1/u),r=b*(1/v);
    float cosine=dot(l,r);
    if(cosine<-.15f || dot(l,na)<.35f || dot(r,nb)<.35f)return {};
    // Между редкими сечениями не оставляем прямой сегмент на силуэте.
    float axial=std::clamp((std::abs(d.x)-3.f)/4.f,0.f,1.f);
    float drape=axial*(kind==Region::trousers?.19f:.12f);
    if(cosine>.965f && !axial)return {};
    float radius=(u+v)*.5f;
    return unitVector(l+r)*weight*std::min(.48f,drape+radius*(1-std::sqrt(.5f+.5f*cosine))*.88f);
}
}
