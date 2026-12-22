/**
 * Чтение покадровой геометрии Quake и Quake II для пакетной обработки.
 * Адаптер передаёт позиции общему сглаживанию и проверяет результат после
 * квантования. Секции анимации, материалов, нормалей и команд остаются на месте.
 */
#include "catalog.hpp"
#include <cmath>

namespace rse::skin {
namespace {
struct Pose {size_t offset; Vec scale;};
struct Animation {
    Surface surface;
    std::vector<Pose> frames;
    void add(size_t offset,Vec scale,View data) {
        check(scale.x>0 && scale.y>0 && scale.z>0 && length(scale)<10000);
        check(frames.size()<1024 && (frames.size()+1)*surface.faces.size()<=2000000);
        slice(data,offset,surface.points.size()*4);
        frames.push_back({offset,scale});
    }
};

Animation decode(View data) {
    auto get=[&](size_t pos){return read<unsigned>(data,pos);};
    const bool first=get(0)==0x4f504449;
    check(first?get(4)==6:(get(0)==0x32504449 && get(4)==8));
    const size_t nv=get(first?60:24),nf=get(first?64:32),frames=get(first?68:40);
    check(nv>=3 && nv<=2048 && nf && nf<=4096 && frames && frames<=1024);
    Animation model;
    model.surface.points.resize(nv);
    model.surface.weights.resize(nv);
    if(first) {
        auto skins=get(48);
        const size_t pixels=size_t(get(52))*get(56);
        check(skins && skins<=256 && pixels && pixels<=data.size());
        size_t pos=84;
        for(unsigned i=0;i<skins;++i) {
            auto type=get(pos);
            pos+=4;
            check(type<=1);
            if(!type)pos+=pixels;
            else {
                auto n=get(pos);
                check(n && n<=1024);
                pos+=4+n*(4+pixels);
            }
            check(pos<=data.size());
        }
        pos+=12*nv;
        for(size_t i=0;i<nf;++i,pos+=16)
            model.surface.faces.push_back(read<Tri>(data,pos+4));
        for(unsigned i=0;i<frames;++i) {
            auto type=get(pos);
            pos+=4;
            check(type<=1);
            unsigned count=1;
            if(type) {
                count=get(pos);
                check(count && count<=1024);
                pos+=12+count*4;
            }
            for(unsigned j=0;j<count;++j,pos+=24+nv*4)
                model.add(pos+24,read<Vec>(data,8),data);
        }
    } else {
        const size_t stride=get(16),tri=get(52),start=get(56),end=get(64);
        check(stride==40+nv*4 && tri>=68 && tri+nf*12<=start &&
              start+stride*frames<=get(60) && get(60)+4ull*get(36)<=end && end<=data.size());
        for(size_t i=0;i<nf;++i) {
            auto t=read<std::array<uint16_t,3>>(data,tri+12*i);
            model.surface.faces.push_back({t[0],t[1],t[2]});
        }
        for(size_t i=0;i<frames;++i)
            model.add(start+i*stride+40,read<Vec>(data,start+i*stride),data);
    }
    return model;
}

Vec decodePoint(View data,size_t pos,Vec scale) {
    return {data[pos]*scale.x,data[pos+1]*scale.y,data[pos+2]*scale.z};
}

}

// Сдвиг в один код координаты иногда меняет ориентацию тонкого треугольника.
bool stablePose(const Surface& src,const Surface& dst) {
    for(auto f:src.faces) {
        auto normal=[&](const auto& p){return cross(p[f[1]]-p[f[0]],p[f[2]]-p[f[0]]);};
        auto a=normal(src.points),b=normal(dst.points);
        if(dot(a,b)<.8f*length(a)*length(b) || dot(a,b)<.35f*dot(a,a))return false;
    }
    return true;
}

Bytes aliasModel(View data,Report& report) {
    auto model=decode(data);
    auto& src=model.surface;
    Bytes out(data.begin(),data.end());
    unsigned total=0;
    for(auto [offset,scale]:model.frames) {
        for(size_t i=0;i<src.points.size();++i) {
            check(data[offset+i*4+3]<162);
            src.points[i]=decodePoint(data,offset+i*4,scale);
        }
        auto dst=smooth(src,0);
        unsigned moved=0;
        for(size_t i=0;i<src.points.size();++i) {
            auto p=dst.mesh.points[i];
            size_t at=offset+i*4;
            for(float value:{p.x/scale.x,p.y/scale.y,p.z/scale.z}) {
                check(std::isfinite(value));
                out[at++]=uint8_t(std::round(std::clamp(value,0.f,255.f)));
            }
            auto q=decodePoint(out,offset+i*4,scale);
            moved+=length(src.points[i]-q)>0;
            dst.mesh.points[i]=q;
        }
        if(!moved)continue;
        if(!stablePose(src,dst.mesh)) {
            std::copy_n(data.begin()+offset,src.points.size()*4,out.begin()+offset);
            continue;
        }
        total+=moved;
        if(report.empty())report.push_back({src,std::move(dst),"alias"});
    }
    if(total)report.front().after.moved=total;
    return out;
}

namespace {
Surface firstPose(View part) {
    const size_t count=read<unsigned>(part,80),faces=read<unsigned>(part,84);
    const size_t xyz=read<unsigned>(part,100),tri=read<unsigned>(part,88);
    check(count<=4096 && faces<=8192);
    Surface s;
    for(size_t i=0;i<count;++i) {
        auto p=read<std::array<int16_t,3>>(part,xyz+8*i);
        s.points.push_back({p[0]/64.f,p[1]/64.f,p[2]/64.f});
    }
    for(size_t i=0;i<faces;++i) {
        auto f=read<Tri>(part,tri+i*12);
        for(auto index:f)check(index<count);
        s.faces.push_back(f);
    }
    return s;
}
}

Bytes animatedMD3(View data,Report& report) {
    auto out=convertMD3(data);
    if(out.empty())return {};
    size_t a=read<unsigned>(data,100),b=read<unsigned>(out,100);
    auto parts=read<unsigned>(data,84);
    for(unsigned i=0;i<parts;++i) {
        auto src=slice(data,a,read<unsigned>(data,a+104));
        auto dst=slice(out,b,read<unsigned>(out,b+104));
        Result r;
        r.mesh=firstPose(dst);
        report.push_back({firstPose(src),std::move(r),std::to_string(i)});
        a+=src.size();
        b+=dst.size();
    }
    check(a==data.size() && b==out.size());
    return out;
}
}
