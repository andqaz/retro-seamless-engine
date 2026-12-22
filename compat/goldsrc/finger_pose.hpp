/**
 * Поворот трёх фаланг вокруг их локальных центров в позе кисти Studio.
 * Данные JNT2 добавляются упаковщиком Anatomy. Направление кисти и расстояния
 * до соседних костей задают независимый угол каждого пальца без часов кадра.
 */
#pragma once
#include "wrist_frame.hpp"

namespace rse::studio {
namespace fingers {
constexpr unsigned rings=4, sides=7, pointsPerDigit=30, digits=5;
constexpr unsigned jointRecord=92,wristRing=18,palmPoints=4*wristRing;
constexpr unsigned stride=pointsPerDigit*sizeof(Point);
static_assert(sizeof(Point)==12);
using Chain=std::array<Point,rings>;
using Hand=std::array<Chain,digits>;

/// Поворот Родрига вокруг единичной оси в системе координат запястья.
struct Rotation {
    Point axis;
    float cosine,sine;
    Rotation(Point a,float angle):axis(a),cosine(std::cos(angle)),sine(std::sin(angle)){}
    Point operator()(Point v)const{
        return v*cosine+cross(axis,v)*sine+axis*(dot(axis,v)*(1-cosine));
    }
};

inline Point readPoint(const unsigned char* source,unsigned offset){
    Point p;
    std::memcpy(&p,source+offset,sizeof(p));
    return p;
}

/// Восстанавливает центры из колец без зависимости от индексов соседних сеток.
inline Hand centers(const unsigned char* src,unsigned start){
    Hand hand{};
    for(unsigned d=0;d<digits;++d){
        for(unsigned r=0;r<rings;++r){
            Point sum{};
            for(unsigned j=0;j<sides;++j)
                sum=sum+readPoint(src,start+d*stride+(r*sides+j)*12);
            hand[d][r]=sum*(1.f/sides);
        }
    }
    return hand;
}

inline float smooth(float t){
    t=std::clamp(t,0.f,1.f);
    return t*t*(3-2*t);
}

/// Повороты сегментов сохраняют их длину. Нормали на кольце используют
/// среднее соседних углов, чтобы на сгибе не появлялось ребра освещения.
inline void bend(const unsigned char* src,unsigned char* out,unsigned pos,unsigned normals,
                 const Chain& joints,Point axis,float curl){
    constexpr float jointsAt[]={.32f,.76f,1.f};
    constexpr float ringsAt[]={0.f,.54f,.88f,1.f};
    Point next=joints[0];
    for(unsigned r=0;r<rings;++r){
        if(r)next=next+Rotation(axis,jointsAt[r-1]*curl)(joints[r]-joints[r-1]);
        const Rotation rotate(axis,ringsAt[r]*curl);
        auto write=[&](unsigned vertex){
            const unsigned at=pos+vertex*12,nt=normals+vertex*12;
            const auto local=readPoint(src,at)-joints[r];
            const auto p=next+rotate(local);
            const auto n=rotate(readPoint(src,nt));
            std::memcpy(out+at,&p,12);
            std::memcpy(out+nt,&n,12);
        };
        for(unsigned i=0;i<sides;++i)write(r*sides+i);
        if(!r)write(28);
        if(r==3)write(29);
    }
}

/// Обрабатывает только JNT2. Оригинальные DIG1 продолжают использовать
/// прежний путь. Некорректные смещения отклоняются до записи в кеш.
template<class Write>
bool pose(const unsigned char* src,const BoneMatrix* bones,unsigned samplesAt,
          unsigned samples,unsigned hand,unsigned extra,unsigned count,unsigned table,
          float height,Write& touch,std::vector<unsigned char>& copy){
    auto number=[&](unsigned at){
        unsigned result{};
        std::memcpy(&result,src+at,4);
        return result;
    };
    constexpr unsigned vertices=digits*pointsPerDigit+palmPoints;
    constexpr unsigned bytes=vertices*sizeof(Point);
    const auto part=number(hand),start=number(hand+4),bone=number(hand+8);
    const auto nt=number(extra),base=number(part+100),size=number(part+92);
    if(nt<244 || nt>table || bytes>table-nt || nt<base || (nt-base)%12 ||
       size>2048 || (nt-base)/12+vertices>size)return false;
    auto axis=readPoint(src,extra+4),forward=readPoint(src,extra+16);
    if(!(std::abs(dot(axis,axis)-1)<.001f && std::abs(dot(forward,forward)-1)<.001f &&
         std::abs(dot(axis,forward))<.001f))return false;
    const auto& wrist=bones[bone];
    const auto parent=number(extra+28),offset=number(part+88);
    if(parent>=count || parent==bone || (start-offset)/12+vertices>number(part+80) ||
       start>table || bytes>table-start)return false;
    WristFrame frame;
    if(!frame.bind(wrist,bones[parent],[&](unsigned k){return readPoint(src,extra+32+k);},height))return false;
    const Point palm=readPoint(src,hand+16),origin=wrist.map(frame.map(palm));
    const auto joints=centers(src,start);
    Hand probes{};
    std::array<float,digits> distance{};
    distance.fill(height*height);
    std::array<Point,digits> contactAxis{};
    std::array<float,digits> influence{};
    for(unsigned d=0;d<digits;++d)
        for(unsigned r=0;r<rings;++r)probes[d][r]=wrist.map(frame.map(joints[d][r]));
    const float cutoff=.0144f*height*height;
    for(unsigned i=0;i<samples;++i){
        const auto at=samplesAt+i*16,other=number(at);
        if(other>=count)return false;
        if(other==bone || other==parent)continue;
        auto p=bones[other].map(readPoint(src,at+4));
        auto delta=p-origin;
        if(dot(delta,delta)>cutoff)continue;
        for(unsigned d=0;d<digits;++d)
            for(unsigned r=1;r<rings;++r){
                auto a=p-probes[d][r];
                const float squared=dot(a,a);
                distance[d]=std::min(distance[d],squared);
                // Суммарный момент от соседних костей вокруг шва рукава.
                // Плавная весовая функция не выбирает одну случайную точку
                // при переходе с одного участка корпуса на другой.
                if(squared<.001225f*height*height){
                    auto away=probes[d][r]-bones[other].position();
                    const float weight=1-squared/(.001225f*height*height);
                    const float magnitude=std::sqrt(dot(away,away));
                    if(magnitude>.001f*height){
                        auto lever=probes[d][r]-wrist.map(frame.origin);
                        contactAxis[d]=contactAxis[d]+cross(lever,away)*(weight*weight/magnitude);
                        influence[d]+=weight*weight;
                    }
                }
            }
    }
    Point torque{};
    for(unsigned d=0;d<digits;++d)
        torque=torque+contactAxis[d]*(1.f/(height*(.48f+influence[d])));
    const float amplitude=std::sqrt(dot(torque,torque));
    if(amplitude>.0001f){
        Point a=torque*(1/amplitude);
        auto component=[&](unsigned j){
            return wrist.row[0][j]*a.x+wrist.row[1][j]*a.y+wrist.row[2][j]*a.z;
        };
        // Ограниченный поворот всего запястья не укорачивает фаланги.
        Rotation adjust({component(0),component(1),component(2)},.185f*smooth(amplitude/.106f));
        frame.x=adjust(frame.x);
        frame.y=adjust(frame.y);
        frame.z=adjust(frame.z);
    }
    const Point along=wrist.map(frame.direction(forward))-wrist.position();
    const float tilt=smooth(.65f+.62f*along.z);
    touch(start,bytes);
    touch(nt,bytes);
    constexpr float neutral[]={.13f,.47f,.62f,.78f,.92f};
    constexpr float response[]={.17f,.61f,.67f,.75f,.83f};
    // В контакте с широкой поверхностью ладонь раскрывается. Каждый палец
    // сохраняет собственный добавочный сгиб и неизменную длину.
    const auto closest=*std::min_element(distance.begin(),distance.end());
    const float grip=smooth((.032f-std::sqrt(closest)/height)/.019f);
    for(unsigned d=0;d<digits;++d){
        const float contact=smooth((.066f-std::sqrt(distance[d])/height)/.046f);
        const float relaxed=neutral[d]+response[d]*(.45f*tilt+contact);
        const float angle=relaxed*(1.f-grip*(d ? .92f : .77f))-grip*(d ? .15f : .35f);
        bend(src,copy.data(),start+d*stride,nt+d*stride,joints[d],axis,angle);
    }
    // Центр поворота между запястьем и пястью сохраняет край рукава
    // неподвижным даже при касании предмета всей кистью.
    const auto pivot=frame.anchor+forward*(height*.013f);
    const Rotation extend(axis,-.32f*grip);
    for(unsigned v=0;v<vertices;++v){
        const auto pos=start+v*12,normal=nt+v*12;
        const auto* buffer=v<digits*pointsPerDigit?copy.data():src;
        auto point=readPoint(buffer,pos);
        auto light=readPoint(buffer,normal);
        if(grip>0.f && (v<digits*pointsPerDigit || v>=digits*pointsPerDigit+wristRing)){
            point=pivot+extend(point-pivot);
            light=extend(light);
        }
        const auto p=frame.map(point);
        const auto n=frame.direction(light);
        std::memcpy(copy.data()+pos,&p,12);
        std::memcpy(copy.data()+normal,&n,12);
    }
    return true;
}
}
}
