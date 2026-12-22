/**
 * Обработка статических треугольных объектов 3D Studio.
 * Обходит только известные уровни вложенности, оставляет UV, материалы,
 * матрицы и группы сглаживания в исходных секциях файла.
 */
#include "catalog.hpp"

namespace rse::skin {
namespace {
template<class F> void visit(View data,size_t start,size_t end,F callback) {
    check(end<=data.size() && start<=end);
    for(size_t pos=start;pos<end;) {
        size_t size=read<unsigned>(data,pos+2);
        check(size>=6 && size<=end-pos);
        callback(read<uint16_t>(data,pos),pos+6,pos+size);
        pos+=size;
    }
}

void geometry(View data,Bytes& out,size_t start,size_t end,Report& report) {
    Surface s;
    size_t points=0;
    visit(data,start,end,[&](unsigned id,size_t pos,size_t stop) {
        if(id!=0x4110 && id!=0x4120)return;
        auto count=read<uint16_t>(data,pos);
        check(count);
        pos+=2;
        if(id==0x4110) {
            check(!points && pos+12ull*count==stop);
            points=pos;
            s.weights.resize(count);
            for(unsigned i=0;i<count;++i)s.points.push_back(read<Vec>(data,pos+12*i));
        } else {
            check(s.faces.empty() && pos+8ull*count<=stop);
            for(unsigned i=0;i<count;++i) {
                auto f=read<std::array<uint16_t,3>>(data,pos+8*i);
                s.faces.push_back({f[0],f[1],f[2]});
            }
        }
    });
    if(!points || s.faces.empty())return;
    auto result=smooth(s,0);
    if(!result.moved)return;
    for(size_t i=0;i<s.points.size();++i)put(out,points+i*12,result.mesh.points[i]);
    report.push_back({std::move(s),std::move(result),std::to_string(start)});
}

void object(View data,Bytes& out,size_t start,size_t end,Report& report) {
    size_t pos=start;
    while(pos<end && data[pos])++pos;
    check(pos<end);
    visit(data,pos+1,end,[&](unsigned id,size_t a,size_t b) {
        if(id==0x4100)geometry(data,out,a,b,report);
    });
}
}

Bytes studio3ds(View data,Report& report) {
    check(read<uint16_t>(data,0)==0x4d4d && read<unsigned>(data,2)==data.size());
    Bytes out(data.begin(),data.end());
    visit(data,6,data.size(),[&](unsigned id,size_t start,size_t end) {
        if(id!=0x3d3d)return;
        visit(data,start,end,[&](unsigned tag,size_t a,size_t b) {
            if(tag==0x4000)object(data,out,a,b,report);
        });
    });
    return out;
}
}
