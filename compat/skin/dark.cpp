/**
 * Чтение объектов LGMD и суставных моделей LGMM из Dark Engine.
 * Границы суставов и растягиваемые вершины защищены от сглаживания.
 */
#include "legacy.hpp"
namespace rse::skin {
namespace {
void objectMesh(View data,Surface& s,size_t& start) {
    auto version=read<unsigned>(data,4);
    check(version==3 || version==4);
    size_t count=read<uint16_t>(data,62);
    start=read<unsigned>(data,86);
    check(start>=110 && start+12*count<=read<unsigned>(data,90));
    s.weights.resize(count);
    size_t pos=read<unsigned>(data,98),end=read<unsigned>(data,102);
    check(pos>=start+12*count && pos<end && end<=data.size());
    for(unsigned i=0;i<read<uint16_t>(data,60);++i) {
        auto textured=(read<uint8_t>(data,pos+4)&7)==3;
        auto n=read<uint8_t>(data,pos+5);
        check(n>=3);
        for(unsigned j=2;j<n;++j) {
            s.faces.push_back({read<uint16_t>(data,pos+12),read<uint16_t>(data,pos+10+j*2),
                               read<uint16_t>(data,pos+12+j*2)});
            check(s.faces.size()<=200000);
        }
        pos+=12+n*(textured?6:4)+(version==4);
    }
    check(pos==end);
}

void jointMesh(View data,Surface& s,size_t& start) {
    check(read<unsigned>(data,4)==2 || read<unsigned>(data,4)==1);
    size_t n=read<uint16_t>(data,26),nf=read<uint16_t>(data,24),blend=read<unsigned>(data,28);
    size_t joint=read<unsigned>(data,44),tri=read<unsigned>(data,48);
    start=read<unsigned>(data,56);
    check(blend<=n && joint>=72 && joint+16ull*data[23]<=tri && tri+nf*16<=start &&
          start+12*n<=read<unsigned>(data,60));
    for(size_t i=0;i<n;++i)s.weights.push_back(256+i);
    for(unsigned i=0;i<data[23];++i,joint+=16) {
        size_t count=read<uint16_t>(data,joint+4),first=read<uint16_t>(data,joint+6);
        if(!count)continue;
        check(first+count<=n);
        for(size_t j=first;j<first+count && j<n-blend;++j)s.weights[j]=i;
    }
    for(size_t i=0;i<nf;++i)s.faces.push_back(tri16(data,tri+i*16));
}
}
void darkMesh(Bytes& data,Report& log) {
    Surface s;
    size_t start=0;
    auto magic=read<unsigned>(data,0);
    if(magic==0x444d474c)objectMesh(data,s,start);
    else if(magic==0x4d4d474c)jointMesh(data,s,start);
    else return;
    std::vector<size_t> positions;
    for(size_t i=0;i<s.weights.size();++i)positions.push_back(start+12*i);
    adjust(data,std::move(s),positions,log);
}
}
