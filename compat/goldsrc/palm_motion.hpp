/**
 * Анимация цельной ладони на запястье Studio без зависимости от порядка фаланг.
 * PAL1 несёт второй вариант сгиба и плавность привязки к манжете. На каждый
 * проход используются готовые локальные координаты и действующие матрицы костей.
 */
#pragma once
#include "finger_pose.hpp"

namespace rse::studio {
namespace fingers {
constexpr unsigned supportCount=12;
constexpr unsigned proxyBytes=4+supportCount*sizeof(Point);

/// При сближении запястий или головы выбирает небольшой поворот всей ладони.
/// Использует одинаковую исходную позу обеих рук, без зависимости от порядка отрисовки.
inline void avoidOverlap(WristFrame& frame,const BoneMatrix& wrist,const BoneMatrix& other,
                         const unsigned char* src,unsigned here,unsigned there,Point head,float height){
    const auto pivot=wrist.map(frame.origin);
    const auto delta=pivot-other.position(),toHead=pivot-head;
    const bool pair=dot(delta,delta)<.05f*height*height;
    const bool nearHead=dot(toHead,toHead)<.0324f*height*height;
    if(!pair && !nearHead)return;
    Point targets[supportCount]{};
    if(pair)for(unsigned i=0;i<supportCount;++i)
        targets[i]=other.map(readPoint(src,there+4+i*12));
    for(int step=0;step<3;++step){
        Point torque{};
        float weight=.0003f*height*height;
        for(unsigned i=0;i<supportCount;++i){
            const auto position=wrist.map(frame.map(readPoint(src,here+4+i*12)));
            const auto arm=position-pivot;
            auto repel=[&](Point center,float radius){
                Point d=position-center;
                const float squared=dot(d,d);
                if(squared>=radius*radius)return;
                const float distance=std::sqrt(squared+.000001f*height*height);
                const float scale=1-distance/radius;
                torque=torque+cross(arm,d)*(scale*(radius-distance)/distance);
                weight+=dot(arm,arm)*scale;
            };
            if(nearHead)repel(head,.071f*height);
            if(pair)for(auto target:targets)repel(target,.032f*height);
        }
        const auto length=std::sqrt(dot(torque,torque));
        if(length<.000001f)return;
        auto project=[&](unsigned k){
            return (torque.x*wrist.row[0][k]+torque.y*wrist.row[1][k]+torque.z*wrist.row[2][k])/length;
        };
        Rotation turn({project(0),project(1),project(2)},std::min(.165f,.94f*length/weight));
        frame.x=turn(frame.x);
        frame.y=turn(frame.y);
        frame.z=turn(frame.z);
    }
}
}

/// Обновляет только подготовленный диапазон ладони. Некорректные размеры, оси
/// или индексы отменяют применение всего временного кадра модели.
template<class Write>
bool flexPalms(const unsigned char* src,const BoneMatrix* bones,unsigned at,unsigned end,
               unsigned boneCount,float height,std::vector<unsigned char>& copy,Write& touch){
    if(at>end || end-at<8 || std::memcmp(src+at,"PAL1",4))return true;
    const auto read=[src](unsigned offset){
        unsigned result{};
        std::memcpy(&result,src+offset,sizeof(result));
        return result;
    };
    const auto hands=read(at+4);
    if(hands!=2 || end-at<24+2*fingers::proxyBytes)return false;
    at+=8;
    const auto skull=read(at);
    if(skull>=boneCount)return false;
    const auto head=bones[skull].map(fingers::readPoint(src,at+4));
    const unsigned samples=at+16;
    at=samples+2*fingers::proxyBytes;
    for(unsigned h=0;h<hands;++h){
        constexpr unsigned header=92, stride=28;
        if(end-at<header)return false;
        const unsigned part=read(at),first=read(at+4),size=read(at+8);
        const unsigned bone=read(at+12),parent=read(at+16);
        if(part<244 || part>end-112 || bone>=boneCount || parent>=boneCount ||
           bone==parent || !size || size>2048 || size>(end-at-header)/stride)return false;
        const unsigned count=read(part+80),vp=read(part+88),np=read(part+100);
        if(count>2048 || size>count || first>count-size || count!=read(part+92) ||
           vp<244 || np<244 || vp>at || np>at || count>(at-vp)/12 || count>(at-np)/12)return false;
        const auto point=[src](unsigned offset){return fingers::readPoint(src,offset);};
        const auto& wrist=bones[bone];
        const auto& forearm=bones[parent];
        fingers::WristFrame frame;
        if(!frame.bind(wrist,forearm,[&](unsigned k){return point(at+20+k);},height))return false;
        const auto here=samples+h*fingers::proxyBytes;
        const auto there=samples+(1-h)*fingers::proxyBytes;
        if(read(here)!=bone || read(there)>=boneCount)return false;
        fingers::avoidOverlap(frame,wrist,bones[read(there)],src,here,there,head,height);
        const auto forward=point(at+80);
        if(!(std::abs(dot(forward,forward)-1.f)<.001f))return false;
        const auto aim=wrist.map(frame.direction(forward))-wrist.position();
        // Направление руки в мире задаёт только степень сгиба, без привязки к камере.
        const auto curl=fingers::smooth(.31f+.57f*aim.z);
        auto local=[&](Point d){
            auto component=[&](unsigned k){
                return wrist.row[0][k]*d.x+wrist.row[1][k]*d.y+wrist.row[2][k]*d.z;
            };
            return Point{component(0),component(1),component(2)};
        };
        const auto axis=[&](unsigned k){return local(forearm.map(point(at+44+12*k))-forearm.position());};
        Point x=axis(0),y=axis(1),z=axis(2);
        const auto rigid=[&](Point d){return x*d.x+y*d.y+z*d.z;};
        at+=header;
        touch(vp+12*first,12*size);
        touch(np+12*first,12*size);
        for(unsigned i=first;i<first+size;++i,at+=stride){
            const auto pos=vp+12*i,dir=np+12*i;
            float blend;
            std::memcpy(&blend,src+at,sizeof(float));
            if(!(blend>=0 && blend<=1))return false;
            auto p=point(pos)*(1-curl)+point(at+4)*curl;
            auto n=point(dir)*(1-curl)+point(at+16)*curl;
            p=frame.map(p)*blend+(frame.origin+rigid(p-frame.anchor))*(1-blend);
            n=frame.direction(n)*blend+rigid(n)*(1-blend);
            const float norm=dot(n,n);
            if(!(norm>.0001f && norm<4 && dot(p,p)<height*height))return false;
            n=n*(1/std::sqrt(norm));
            std::memcpy(copy.data()+pos,&p,12);
            std::memcpy(copy.data()+dir,&n,12);
        }
    }
    return true;
}
}
