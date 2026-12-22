/**
 * Перенос позы кисти к реальному срезу рукава в GoldSrc.
 * Упаковщик передаёт опору в двух системах костей. Ортогональную
 * коррекцию применяем ко всей ладони и фалангам без изменения длины.
 */
#pragma once
#include "actor_shadow.hpp"

namespace rse::studio::fingers {
/// Единое преобразование вершины и направления нормали в локальных осях кисти.
struct WristFrame {
    Point origin{},anchor{},x{},y{},z{};
    Point direction(Point p)const{return x*p.x+y*p.y+z*p.z;}
    Point map(Point p)const{return origin+direction(p-anchor);}

    /// Сохраняет опору на предплечье и ограничивает скручивание у сгиба.
    /// Возвращает false при повреждённых координатах секции JNT2.
    template<class Read>
    bool bind(const BoneMatrix& wrist,const BoneMatrix& parent,Read read,float height){
        auto local=[&](Point p){
            auto project=[&](unsigned k){
                return p.x*wrist.row[0][k]+p.y*wrist.row[1][k]+p.z*wrist.row[2][k];
            };
            return Point{project(0),project(1),project(2)};
        };
        anchor=read(0);
        origin=local(parent.map(read(12))-wrist.position());
        if(!(dot(anchor,anchor)<.04f*height*height && dot(origin,origin)<.04f*height*height))
            return false;
        auto basis=[&](unsigned offset,Point unit){
            const auto a=local(parent.map(read(offset))-parent.position());
            return a*.34f+unit*.66f;
        };
        auto normalize=[](Point& p){
            const auto length=dot(p,p);
            if(!(length>.0001f && length<4.f))return false;
            p=p*(1.f/std::sqrt(length));
            return true;
        };
        x=basis(24,{1,0,0});
        y=basis(36,{0,1,0});
        z=basis(48,{0,0,1});
        // Полярное разложение симметрично для левой и правой руки.
        for(unsigned i=0;i<3;++i){
            const Point a=cross(y,z),b=cross(z,x),c=cross(x,y);
            const float determinant=dot(x,a);
            if(!(determinant>.01f && determinant<8.f))return false;
            const float k=1.f/determinant;
            x=(x+a*k)*.5f;
            y=(y+b*k)*.5f;
            z=(z+c*k)*.5f;
        }
        if(!normalize(x))return false;
        z=cross(x,y);
        if(!normalize(z))return false;
        y=cross(z,x);
        return true;
    }
};
}

