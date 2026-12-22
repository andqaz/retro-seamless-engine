/**
 * Сборка контрольных поз из скелета и сжатых каналов Studio v10.
 * Хранит только матрицы. Размер выборки ограничен независимо от размера файла.
 */
#include "studio_pose.hpp"

namespace rse::skin {
namespace {
int sample(View data,size_t pos,unsigned frame){
    for(;;){
        unsigned valid=read<uint8_t>(data,pos),span=read<uint8_t>(data,pos+1);
        check(valid && valid<=span);
        if(frame<span)return read<int16_t>(data,pos+2+2*std::min(frame,valid-1));
        frame-=span;
        pos+=2+valid*2;
    }
}
StudioPose decode(View data,unsigned count,size_t start,size_t anim,unsigned time){
    StudioPose pose;
    for(unsigned i=0;i<count;++i){
        size_t bone=start+112*i;
        auto p=read<std::array<float,12>>(data,bone+64);
        const int parent=read<int>(data,bone+32);
        check(parent>=-1 && parent<int(i));
        if(anim){
            size_t base=anim+12*i;
            for(unsigned j=0;j<6;++j){
                const auto at=read<uint16_t>(data,base+2*j);
                if(at)p[j]+=float(sample(data,base+at,time))*p[6+j];
            }
        }
        for(float v:p)check(std::isfinite(v));
        const float a=std::cos(p[3]),b=std::cos(p[4]),c=std::cos(p[5]);
        const float u=std::sin(p[3]),v=std::sin(p[4]),w=std::sin(p[5]);
        StudioTransform t{{c*b,w*b,-v},{c*v*u-w*a,w*v*u+c*a,b*u},
                          {c*v*a+w*u,w*v*a-c*u,b*a},{p[0],p[1],p[2]}};
        if(parent>=0){
            const auto& m=pose[parent];
            t={m.rotate(t.x),m.rotate(t.y),m.rotate(t.z),m.apply(t.offset)};
        }
        pose.push_back(t);
    }
    return pose;
}
}
std::vector<StudioPose> studioPoses(View data){
    unsigned bones=read<unsigned>(data,140),sequences=read<unsigned>(data,164);
    size_t start=read<unsigned>(data,144),table=read<unsigned>(data,168);
    check(bones>0 && bones<=128 && sequences<=4096);
    std::vector<StudioPose> result{decode(data,bones,start,0,0)};
    // Для коротких клипов важен последний кадр, даже если длина чётная.
    // В циклах перемещения дополнительно проверяем промежуточные положения.
    constexpr size_t poseLimit=256;
    for(bool moving:{true,false})for(unsigned i=0;i<sequences && result.size()<poseLimit;++i){
        const size_t s=table+i*176;
        const auto name=read<std::array<char,32>>(data,s);
        const std::string label(name.begin(),std::find(name.begin(),name.end(),char{}));
        const auto activity=read<int>(data,s+40);
        if(moving!=(activity==3 || activity==4 || label=="walk" || label=="run"))continue;
        const auto frames=read<unsigned>(data,s+56);
        const auto anim=read<unsigned>(data,s+124);
        if(read<int>(data,s+156)!=0 || read<int>(data,s+120)!=1 || !anim || !frames || frames>4096)continue;
        const unsigned stride=moving?std::max(1u,frames/48):std::max(1u,frames/2);
        for(unsigned j=0;j<frames && result.size()<poseLimit;j+=stride)
            result.push_back(decode(data,bones,start,anim,j));
        if((frames-1)%stride && result.size()<poseLimit)
            result.push_back(decode(data,bones,start,anim,frames-1));
    }
    return result;
}
}
