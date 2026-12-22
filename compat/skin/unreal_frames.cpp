/**
 * Декодирование поз UE1. Для каждой анимации строит общее соседство,
 * оставляет открытые рёбра и спецвершины неподвижными и проверяет
 * ориентацию граней после упаковки в 11/11/10 или 16/16/16 бит.
 */
#include "unreal.hpp"
#include <set>

namespace rse::skin {
namespace {
void skipLazy(UnrealCursor& c) {
    size_t end=c.next<unsigned>();
    check(end>c.pos);
    c.take(end-c.pos);
}

Surface layout(UnrealCursor& c,bool lod,unsigned& nv,unsigned& frames) {
    Surface s;
    auto end=c.next<unsigned>();
    auto triangles=c.array(20);
    check(c.pos==end);
    for(unsigned i=c.count(10000);i;--i) {
        c.index();c.index();c.take(8);
        for(unsigned k=c.count(10000);k;--k){c.take(4);c.index();}
        c.take(4);
    }
    skipLazy(c);
    c.take(41);
    skipLazy(c);
    for(unsigned i=c.count();i;--i)c.index();
    c.array(25);c.array(16);
    nv=c.next<unsigned>();frames=c.next<unsigned>();
    check(nv && nv<=65535 && frames && frames<=8192);
    if(!lod) {
        for(size_t i=0;i<triangles.size();i+=20)s.faces.push_back(tri16(triangles,i));
        return s;
    }
    c.take(52);c.array(4);c.array(2);c.array(2);
    auto faces=c.array(8);
    c.array(2);
    auto wedges=c.array(4);
    c.array(8);c.array(8);
    auto normal=c.next<unsigned>(),special=c.next<unsigned>();
    check(normal<=nv && special==nv-normal);
    c.take(24);
    check(c.count()==0);
    for(size_t i=0;i<faces.size();i+=8) {
        auto f=tri16(faces,i);
        for(auto& v:f)v=special+read<uint16_t>(wedges,4*v);
        s.faces.push_back(f);
    }
    return s;
}

Vec decode(View bytes,size_t stride,size_t p) {
    if(stride==8)return {float(read<int16_t>(bytes,p)),float(read<int16_t>(bytes,p+2)),float(read<int16_t>(bytes,p+4))};
    auto bits=read<unsigned>(bytes,p);
    return {float(int(bits<<21)>>21),float(int(bits<<10)>>21),float(int(bits)>>22)};
}
void encode(Bytes& bytes,size_t stride,size_t p,Vec v) {
    if(stride==8) {
        put(bytes,p,int16_t(std::round(v.x)));put(bytes,p+2,int16_t(std::round(v.y)));put(bytes,p+4,int16_t(std::round(v.z)));
    } else {
        auto x=unsigned(int(std::round(v.x)))&2047,y=unsigned(int(std::round(v.y)))&2047;
        put(bytes,p,x|(y<<11)|(unsigned(int(std::round(v.z)))<<22));
    }
}
}

void unrealFrames(Bytes& out,UnrealCursor c,bool lod,Report& log) {
    auto end=c.next<unsigned>(),total=c.count(4000000);
    check(total && end>c.pos && end<=c.data.size());
    auto start=c.pos,stride=(end-c.pos)/total;
    check((stride==4 || stride==8) && start+total*stride==end);
    c.pos=end;
    unsigned n=0,frames=0;
    auto s=layout(c,lod,n,frames);
    check(n*frames==total && !s.faces.empty() && s.faces.size()*frames<=8000000);
    std::vector<std::set<unsigned>> ring(n);
    for(auto face:s.faces)for(auto i:face)for(auto j:face) {
        check(i<n && j<n);
        if(i!=j)ring[i].insert(j);
    }
    s.weights.resize(n);
    s.points.resize(n);
    Bytes copy(out.begin()+start,out.begin()+end);
    unsigned moved=0;
    std::vector<unsigned> free;
    Surface first;
    Result result;
    for(unsigned frame=0;frame<frames;++frame) {
        size_t at=frame*n*stride;
        for(unsigned j=0;j<n;++j)s.points[j]=decode(copy,stride,at+j*stride);
        if(!frame) {
            auto allowed=smooth(s,0);
            for(unsigned j=0;j<n;++j)if(length(allowed.mesh.points[j]-s.points[j])>.01f)free.push_back(j);
            if(free.empty())return;
        }
        auto dst=s;
        unsigned changes=0;
        for(auto j:free) {
            Vec sum{};
            for(auto k:ring[j])sum=sum+s.points[k];
            auto next=s.points[j]+(sum*(1.f/float(ring[j].size()))-s.points[j])*(qualityLevel*.028f);
            encode(copy,stride,at+j*stride,next);
            dst.points[j]=decode(copy,stride,at+j*stride);
            changes+=length(dst.points[j]-s.points[j])>0;
        }
        if(changes && !stablePose(s,dst)) {
            std::copy_n(out.begin()+start+at,n*stride,copy.begin()+at);
            continue;
        }
        if(!moved && changes){first=s;result.mesh=std::move(dst);}
        moved+=changes;
    }
    if(!moved)return;
    result.moved=moved;
    log.push_back({std::move(first),std::move(result),std::to_string(start)});
    std::copy(copy.begin(),copy.end(),out.begin()+start);
}
}
