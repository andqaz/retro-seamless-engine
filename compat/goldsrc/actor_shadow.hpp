/**
 * Проекции активных частей Studio MDL v10 из открытого интерфейса GoldSrc.
 * Поза берётся из матриц костей текущего кадра. Направления вычисляются
 * в мировых координатах независимо от видимости модели в буфере глубины.
 */
#pragma once
#include "room_field.hpp"
#include "pose_profile.hpp"
#include <cstring>

namespace rse::studio {
using bsp::Point;
struct BoneMatrix {
    float row[3][4];
    Point position()const{return {row[0][3],row[1][3],row[2][3]};}
    Point map(Point p)const{
        auto axis=[&](int i){return p.x*row[i][0]+p.y*row[i][1]+p.z*row[i][2]+row[i][3];};
        return {axis(0),axis(1),axis(2)};
    }
};
struct ActorProjection {
    const unsigned char* header{};
    const void* part{};
    std::vector<Point> pose,contacts;
    std::vector<unsigned short> indices;
    struct Ray {Point cast{},color{};float weight{};};
    std::array<Ray,2> rays{};
    bsp::BounceRay bounce{};
    Point floorOrigin{};
    // Параметры действуют только между двумя вызовами StudioSetHeader.
    Point modelOrigin{},projectionAxis{};
    bool hasBasis{};
    /// Сбрасывает опору при переходе к следующему экземпляру Studio.
    void beginModel(const unsigned char* model){
        header=model;
        part=nullptr;
        hasBasis=false;
    }
    PoseProfile profile{};
    size_t length{};
    template<class T> T read(size_t i)const{
        if(i>length || length-i<sizeof(T))throw std::invalid_argument("Studio range");
        T value{};
        std::memcpy(&value,header+i,sizeof(T));
        return value;
    }
    /// Проверяет диапазоны заголовка и собирает треугольники одной активной части.
    bool skin(const BoneMatrix* bones){
        if(!header || !part || !bones)return false;
        length=76;
        if(read<unsigned>(0)!=0x54534449 || read<int>(4)!=10)return false;
        length=read<unsigned>(72);
        size_t base=reinterpret_cast<uintptr_t>(part)-reinterpret_cast<uintptr_t>(header);
        if(length<244 || length>67108864)return false;
        // Некоторые реализации Studio возвращают адрес текущего указателя
        // модели. Принимаем только смещение внутри опубликованного MDL.
        if(base>length-112){
            const void* model{};
            std::memcpy(&model,part,sizeof(model));
            base=reinterpret_cast<uintptr_t>(model)-reinterpret_cast<uintptr_t>(header);
            if(base>length-112)return false;
        }
        auto count=read<unsigned>(base+80),groups=read<unsigned>(base+72),numBones=read<unsigned>(140);
        if(!count || count>2048 || groups>256 || !numBones || numBones>128)return false;
        pose.resize(count);
        indices.clear();
        for(size_t i=0;i<count;i++){
            auto bone=read<unsigned char>(read<unsigned>(base+84)+i);
            if(bone>=numBones)return false;
            pose[i]=bones[bone].map(read<Point>(read<unsigned>(base+88)+12*i));
            if(!(dot(pose[i],pose[i])<1.e10f))return false;
        }
        for(size_t g=0;g<groups;++g){
            size_t cmd=read<unsigned>(read<unsigned>(base+76)+g*20+4);
            for(;;){
                int n=read<short>(cmd);cmd+=2;
                if(!n)break;
                if(std::abs(n)>2048 || std::abs(n)<3)return false;
                unsigned short first=0,prev=0;
                for(int i=0;i<std::abs(n);++i,cmd+=8){
                    auto index=read<unsigned short>(cmd);
                    if(index>=count || indices.size()>60000)return false;
                    if(i>=2)indices.insert(indices.end(),{first,prev,index});
                    if(i>=2 && n>0)first=prev;
                    if(!i)first=index;
                    prev=index;
                }
            }
        }
        return !indices.empty();
    }
    /// Вычисляет общую для всех частей плоскость пола под началом модели.
    static bool ground(const bsp::RoomField& room,Point origin,float& floor){
        Point top=origin+Point{0,0,8};
        if(!room.visible(top,top))return false;
        float low=top.z-92,high=top.z;
        if(room.visible(top,{top.x,top.y,low}))return false;
        for(int j=0;j<14;++j){
            float z=.5f*(low+high);
            if(room.visible(top,{top.x,top.y,z}))high=z;else low=z;
        }
        floor=high;
        for(auto d:{Point{4,0,0},Point{-4,0,0},Point{0,4,0},Point{0,-4,0}}){
            auto a=Point{top.x,top.y,high+1}+d;
            if(!room.visible(a,a) || room.visible(a,a-Point{0,0,2}))return false;
        }
        return true;
    }
    /// Проверяет опору относительно нижней части текущей позы. Если
    /// плоскость под началом модели режет сетку, ищет пол ниже неё.
    /// При неудаче conflict запрещает возврат к ошибочной проекции.
    bool receiver(const bsp::RoomField& room,Point origin,float& z,bool& conflict)const{
        conflict=false;
        if(pose.empty())return false;
        auto lowest=std::min_element(pose.begin(),pose.end(),
            [](Point a,Point b){return a.z<b.z;});
        bool valid=ground(room,origin,z);
        constexpr float tolerance=3.f;
        if(valid && lowest->z>=z-tolerance)return true;
        conflict=valid || lowest->z<origin.z-tolerance;
        // Центр может находиться внутри основания кресла. В этом случае
        // допустимо заново найти пол непосредственно под ступнями.
        bool blockedCenter=!conflict;
        if(blockedCenter && lowest->z>origin.z+tolerance)return false;
        // Часть вершин может оказаться в ножке стола или за краем ступени.
        // Выборки распределяем по разным участкам нижней части сетки.
        std::array<Point,6> attempts{};
        size_t count=0;
        auto probe=[&](Point p){
            if(p.z>lowest->z+6.f)return false;
            for(size_t i=0;i<count;++i){
                Point d=p-attempts[i];
                if(d.x*d.x+d.y*d.y<16.f)return false;
            }
            attempts[count++]=p;
            if(!ground(room,p,z) || z>lowest->z+tolerance)return false;
            if(blockedCenter && std::abs(z-lowest->z)>tolerance)return false;
            conflict=true;
            return true;
        };
        if(probe(*lowest))return true;
        for(auto p:pose){
            if(count==attempts.size())break;
            if(probe(p))return true;
        }
        return false;
    }

    /// Выбирает видимые лампы один раз на общую плоскость проекции.
    bool selectLight(const bsp::RoomField& room,Point origin,float z,bool conflict){
        Point pivot{origin.x,origin.y,z+34},axis{};
        if(conflict){
            // После смещения опоры точка под исходным центром может
            // оставаться внутри мебели. Берём центр верхней части позы.
            Point center{};
            unsigned count=0;
            for(auto p:pose)if(p.z>z+20.f){center=center+p;++count;}
            if(count){
                center=center*(1.f/count);
                if(room.visible(center,center))pivot=center;
            }
            origin.x=pivot.x;
            origin.y=pivot.y;
        }
        float sum=0;
        rays={};
        for(auto& lamp:room.lights){
            if(!lamp.enabled)continue;
            auto delta=lamp.p-pivot;
            if(delta.z<20)continue;
            float e=bsp::RoomField::energy(lamp,pivot);
            if(e<.002f || !room.visible(pivot,lamp.p))continue;
            auto direction=delta*(1.f/std::max(48.f,delta.z));
            direction.z=0;
            direction=direction*(1.f/std::max(1.f,std::sqrt(dot(direction,direction))));
            axis=axis+direction*e;
            Ray candidate{direction*(-1.f),lamp.color,e};
            for(auto& ray:rays)if(candidate.weight>ray.weight)std::swap(candidate,ray);
            sum+=e;
        }
        if(sum<.01f)return false;
        bounce=bsp::reflectedLight(room,pivot);
        floorOrigin={origin.x,origin.y,z};
        axis=axis*(1/sum);
        axis.z=0;
        axis=axis*(1/std::max(1.f,std::sqrt(dot(axis,axis))));
        for(auto& ray:rays)ray.weight/=sum;
        projectionAxis=axis;
        return true;
    }

    /// Все части текущего экземпляра используют одну опору и направление.
    /// При ошибке в дополнительной части не смешиваем две системы теней.
    bool project(const bsp::RoomField& room,const BoneMatrix* bones,Point origin,bool& conflict){
        if(room.nodes.empty())return false;
        Point shift=origin-modelOrigin;
        if(dot(shift,shift)>.001f)hasBasis=false;
        conflict=hasBasis;
        if(!skin(bones))return false;
        if(!hasBasis){
            float floor{};
            if(!receiver(room,origin,floor,conflict) || !selectLight(room,origin,floor,conflict))return false;
            modelOrigin=origin;
            hasBasis=true;
        }
        conflict=true;
        float z=floorOrigin.z;
        profile={};
        profile.append(pose,floorOrigin);
        contacts.clear();
        for(auto& p:pose){
            float h=p.z-z;
            if(h< -12 || h>164)return false;
            // Точки касания определяются по геометрии у пола, без названий костей.
            if(h<2.4f && h> -2 && contacts.size()<24){
                Point foot{p.x,p.y,z};
                if(std::none_of(contacts.begin(),contacts.end(),[&](Point q){return dot(foot-q,foot-q)<8;}))
                    contacts.push_back(foot);
            }
            p=p-projectionAxis*std::max(0.f,h);
            p.z=z;
        }
        return true;
    }
};
}
