/**
 * Поверхности TAN v2 и SKB v3 в играх на технологиях Ritual.
 * Сохраняет таблицы LOD, привязки к костям и имена материалов.
 * Для скелета разрешены только участки с единственной общей костью.
 */
#include "catalog.hpp"

namespace rse::skin {
namespace {
Surface triangles(View part,size_t count,size_t offset,size_t vertices) {
    check(vertices && vertices<=8192 && count && count<=16384);
    Surface s;
    for(size_t j=0;j<count;++j) {
        auto tri=read<Tri>(part,offset+j*12);
        for(auto id:tri)check(id<vertices);
        s.faces.push_back(tri);
    }
    return s;
}

void skeletal(View part,size_t bones,Bytes& out,size_t base,Report& report) {
    const size_t nv=read<unsigned>(part,72),nf=read<unsigned>(part,68);
    const size_t tri=read<unsigned>(part,80),end=read<unsigned>(part,88);
    size_t pos=read<unsigned>(part,84);
    check(tri>=96 && tri+nf*12<=pos && end+nv*4<=part.size());
    auto s=triangles(part,nf,tri,nv);
    std::vector<size_t> offsets;
    for(size_t i=0;i<nv;++i) {
        auto count=read<unsigned>(part,pos+20);
        check(count && count<=64 && pos+24+count*20<=end);
        pos+=24;
        float sum=0;
        for(unsigned j=0;j<count;++j) {
            check(read<unsigned>(part,pos+j*20)<bones);
            auto w=read<float>(part,pos+j*20+4);
            check(w>=0 && w<=1.001f);
            sum+=w;
        }
        check(std::abs(sum-1.f)<.01f);
        // У смешанных вершин нет общей системы координат без матриц костей.
        // Уникальный ключ блокирует перемещение их самих и смежных граней.
        s.weights.push_back(count==1?read<unsigned>(part,pos):bones+i);
        s.points.push_back(read<Vec>(part,pos+8));
        offsets.push_back(pos+8);
        pos+=count*20;
    }
    check(pos==end);
    auto r=smooth(s,0);
    if(!r.moved)return;
    for(size_t i=0;i<nv;++i)if(s.weights[i]<bones)
        put(out,base+offsets[i],r.mesh.points[i]);
    report.push_back({std::move(s),std::move(r),std::to_string(base)});
}

void animated(View part,View frames,Bytes& out,size_t base,Report& report) {
    const size_t count=read<unsigned>(part,68),nv=read<unsigned>(part,72),nf=read<unsigned>(part,80);
    const size_t tri=read<unsigned>(part,84),xyz=read<unsigned>(part,96);
    check(count*68==frames.size() && tri>=104 && tri+nf*12<=xyz &&
          count*nf<=1000000 && xyz+nv*8*count<=part.size());
    auto s=triangles(part,nf,tri,nv);
    s.weights.resize(nv);
    unsigned moved=0;
    for(size_t frame=0;frame<count;++frame) {
        size_t start=xyz+nv*8*frame;
        Vec k=read<Vec>(frames,frame*68+24);
        check(k.x>=0 && k.y>=0 && k.z>=0 && length(k)<100);
        s.points.clear();
        for(size_t i=0;i<nv;++i) {
            auto p=read<std::array<uint16_t,3>>(part,start+8*i);
            s.points.push_back({k.x*p[0],k.y*p[1],k.z*p[2]});
        }
        auto r=smooth(s,0);
        if(!r.moved)continue;
        auto encode=[](float v,float scale,uint16_t original) {
            return scale>0?uint16_t(std::round(std::clamp(v/scale,0.f,65535.f))):original;
        };
        unsigned changes=0;
        for(size_t i=0;i<nv;++i) {
            auto p=r.mesh.points[i];
            auto at=start+i*8;
            using XYZ=std::array<uint16_t,3>;
            auto old=read<XYZ>(part,at);
            XYZ next{encode(p.x,k.x,old[0]),encode(p.y,k.y,old[1]),encode(p.z,k.z,old[2])};
            if(old==next)continue;
            r.mesh.points[i]={next[0]*k.x,next[1]*k.y,next[2]*k.z};
            put(out,base+at,next);
            ++changes;
        }
        if(!changes)continue;
        check(stablePose(s,r.mesh));
        if(!moved)report.push_back({s,std::move(r),std::to_string(base)});
        moved+=changes;
    }
    if(moved)report.back().after.moved=moved;
}
}

Bytes ritual(View data,Report& report) {
    auto get=[&](size_t at){return read<unsigned>(data,at);};
    const bool skel=get(0)==0x204c4b53 && get(4)==3;
    check(skel || (get(0)==0x204e4154 && get(4)==2));
    size_t count=get(skel?72:80),base=get(skel?84:104);
    check(count && count<=128 && base>=(skel?92u:176u) && get(skel?88:172)==data.size());
    View frames;
    if(!skel) {
        check(get(72) && get(72)<=1024 && get(100)>=176 && get(100)+68ull*get(72)<=base);
        frames=slice(data,get(100),get(72)*68);
    } else check(get(76) && get(76)<=4096 && get(80)>=92 && get(80)+72ull*get(76)<=base);
    Bytes out(data.begin(),data.end());
    size_t work=0;
    for(size_t i=0;i<count;++i) {
        check(get(base)==get(0));
        auto size=get(base+(skel?92:100));
        auto part=slice(data,base,size);
        work+=size_t(get(base+72))*(skel?1:get(72));
        check(work<=2000000);
        if(skel)skeletal(part,get(76),out,base,report);
        else animated(part,frames,out,base,report);
        base+=size;
    }
    return out;
}
}
