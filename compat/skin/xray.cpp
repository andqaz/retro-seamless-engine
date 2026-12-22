/**
 * Скелетные поверхности OGF v4. Пересобирает только графические секции,
 * сохраняет скелет, ссылки анимации, материалы и дальние окна детализации.
 * Новые вершины наследуют идентичную привязку концов ребра.
 */
#include "catalog.hpp"
#include <bit>

namespace rse::skin {
namespace {
using Chunks=std::vector<std::pair<unsigned,Bytes>>;
Chunks parse(View src) {
    Chunks result;
    for(size_t p=0;p<src.size();) {
        unsigned id=read<unsigned>(src,p),n=read<unsigned>(src,p+4);
        auto bytes=slice(src,p+8,n);
        check(result.size()<2048);
        result.emplace_back(id,Bytes(bytes.begin(),bytes.end()));
        p+=8ull+n;
    }
    return result;
}
Bytes pack(const Chunks& chunks) {
    Bytes out;
    for(auto& [tag,b]:chunks) {
        append(out,tag);
        append(out,unsigned(b.size()));
        extend(out,b);
    }
    return out;
}
Bytes& chunk(Chunks& items,unsigned tag) {
    for(auto& [id,b]:items)if(id==tag)return b;
    throw std::invalid_argument("Missing OGF chunk");
}
void process(Chunks& parts,Report& report,unsigned index) {
    auto& header=chunk(parts,1);
    check(header.size()==44 && header[0]==4);
    if(header[1]!=4 && header[1]!=5)return;
    auto& v=chunk(parts,3);
    auto& t=chunk(parts,4);
    auto type=read<unsigned>(v,0),n=read<unsigned>(v,4);
    bool dual=type==0x240e3300;
    if(!dual && type!=0x12071980)return;
    const unsigned stride=dual?64:60,delta=dual?4:0;
    check(n && n<65536 && v.size()==8+size_t(n)*stride);
    Surface surface;
    for(unsigned j=0;j<n;++j) {
        size_t at=8+j*stride;
        surface.points.push_back(read<Vec>(v,at+delta));
        uint64_t key=read<unsigned>(v,at+(dual?0:56));
        if(dual) {
            const auto w=read<float>(v,at+52);
            check(w>=0 && w<=1);
            if((key>>16)!=(key&65535))key|=uint64_t(std::bit_cast<unsigned>(w))<<32;
        }
        surface.weights.push_back(key);
    }
    auto indices=read<unsigned>(t,0);
    check(t.size()==4+2ull*indices && indices%3==0);
    Bytes* windows=header[1]==4?&chunk(parts,6):nullptr;
    auto offset=windows?read<unsigned>(*windows,20):0;
    unsigned faces=windows?read<uint16_t>(*windows,24):indices/3;
    check(faces>0 && faces<=65535 && offset+3ull*faces<=indices);
    if(windows) {
        check(windows->size()==20+8ull*read<unsigned>(*windows,16));
        check(read<uint16_t>(*windows,26)==n);
    }
    for(unsigned i=0;i<faces;++i) {
        auto f=read<std::array<uint16_t,3>>(t,4+2ull*(offset+i*3));
        surface.faces.push_back({f[0],f[1],f[2]});
    }
    auto r=smooth(surface,std::min({qualityLevel==4?faces*3/2:faces/9,65535-n,(65535-faces)/2}));
    if(r.edges.empty() && !r.moved)return;
    for(unsigned i=0;i<n;++i)put(v,8+stride*i+delta,r.mesh.points[i]);
    for(auto [a,b]:r.edges) {
        auto l=8+stride*a,h=8+stride*b;
        Bytes record(v.begin()+l,v.begin()+l+stride);
        put(record,delta,r.mesh.points[(v.size()-8)/stride]);
        for(unsigned axis:{12u,24u,36u}) {
            auto u=read<Vec>(v,l+delta+axis),other=read<Vec>(v,h+delta+axis);
            if(length(u+other)>.1f)put(record,delta+axis,unit(u+other));
        }
        for(unsigned uv:{48u,52u}) {
            unsigned fieldAt=dual?uv+8:uv;
            put(record,fieldAt,(read<float>(v,l+fieldAt)+read<float>(v,h+fieldAt))*.5f);
        }
        extend(v,record);
    }
    field(v,4,r.mesh.points.size());
    if(windows) {
        field(*windows,20,indices);
        put(*windows,24,uint16_t(r.mesh.faces.size()));
        put(*windows,26,uint16_t(r.mesh.points.size()));
    } else t.resize(4);
    for(auto f:r.mesh.faces)for(auto i:f)append(t,uint16_t(i));
    field(t,0,(t.size()-4)/2);
    report.push_back({std::move(surface),std::move(r),std::to_string(index)});
}
}
Bytes xray(View data,Report& report) {
    auto root=parse(data);
    auto& h=chunk(root,1);
    check(h.size()==44 && h[0]==4 && (h[1]==3 || h[1]==10));
    auto& children=chunk(root,9);
    auto parts=parse(children);
    for(auto& [id,b]:parts) {
        auto part=parse(b);
        process(part,report,id);
        b=pack(part);
    }
    children=pack(parts);
    return pack(root);
}
}
