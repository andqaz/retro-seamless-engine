/**
 * Геометрия персонажей KFS и таблица SKD первой версии Max Payne.
 * Сохраняет разбиение по материалам, все UV, веса, число и порядок точек.
 */
#include "skin.hpp"

namespace rse::skin {
namespace {
unsigned number(View data,size_t& p) {
    auto tag=read<uint8_t>(data,p++);
    if(tag==20)return read<uint8_t>(data,p++);
    if(tag==19) {auto v=read<uint16_t>(data,p);p+=2;return v;}
    if(tag==18) {auto v=read<unsigned>(data,p);p+=4;return v;}
    throw std::invalid_argument("Invalid KFS integer");
}
View payload(View data,unsigned kind) {
    for(size_t p=0;p<data.size();) {
        check(read<uint8_t>(data,p)==12);
        auto size=read<unsigned>(data,p+9);
        check(size>=13);
        auto bytes=slice(data,p+13,size-13);
        if(read<uint16_t>(data,p+1)==kind)return bytes;
        p+=size;
    }
    throw std::invalid_argument("Missing character section");
}
}
Bytes remedy(View data,View skd,Report& report) {
    auto model=payload(data,5);
    auto vertices=payload(model,6),tri=payload(model,7),skin=payload(skd,20);
    Surface s;
    size_t p=0;
    auto n=number(vertices,p);
    check(n>0 && n<65536 && vertices.size()==p+13ull*n);
    const size_t start=size_t(vertices.data()-data.data())+p+1;
    for(unsigned i=0;i<n;++i,p+=13) {
        check(vertices[p]==22);
        s.points.push_back(read<Vec>(vertices,p+1));
    }
    p=0;
    std::vector<std::vector<std::pair<unsigned,float>>> bones(n);
    for(unsigned layer=0;layer<3;++layer) {
        auto count=number(skin,p);
        check(count<=n);
        for(unsigned j=0;j<count;++j) {
            auto idx=number(skin,p),bone=number(skin,p);
            check(idx<n && read<uint8_t>(skin,p++)==9);
            auto w=read<float>(skin,p);
            p+=4;
            check(w>=0 && w<=1);
            bones[idx].emplace_back(bone,w);
        }
    }
    std::map<std::vector<std::pair<unsigned,float>>,unsigned> keys;
    for(const auto& binding:bones) {
        check(!binding.empty());
        s.weights.push_back(keys.emplace(binding,unsigned(keys.size())).first->second);
    }
    p=0;
    auto count=number(tri,p);
    check(count && count<200000);
    for(unsigned i=0;i<count;++i) {
        check(read<uint8_t>(tri,p)==12 && read<uint16_t>(tri,p+1)==8);
        auto end=p+read<unsigned>(tri,p+9);
        p+=13;
        check(number(tri,p)==3);
        s.faces.push_back({number(tri,p),number(tri,p),number(tri,p)});
        check(p==end);
    }
    auto r=smooth(s,0);
    Bytes out(data.begin(),data.end());
    for(unsigned i=0;i<n;++i)put(out,start+13*i,r.mesh.points[i]);
    report.push_back({std::move(s),std::move(r),"skin"});
    return out;
}
}
