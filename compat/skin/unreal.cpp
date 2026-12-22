/**
 * Таблицы имён, импортов и экспортов пакетов Unreal. Для UE2 читает
 * стандартные секции и потоки статических сеток, не трогая коллизию.
 */
#include "unreal.hpp"
namespace rse::skin {
namespace {
void staticMesh(Bytes& out,UnrealCursor c,Report& log) {
    auto sections=c.array(14);
    c.take(25);
    auto n=c.count(65535);
    std::vector<size_t> positions;
    for(unsigned i=0;i<n;++i) {
        positions.push_back(c.pos);
        c.take(24);
    }
    c.take(4);
    for(int j=0;j<2;++j){c.array(4);c.take(4);}
    for(unsigned j=c.count(16);j;--j){c.array(8);c.take(8);}
    auto indices=c.array(2);
    Surface s;
    for(size_t p=0;p<sections.size();p+=14) {
        check(read<unsigned>(sections,p)==0);
        size_t first=read<uint16_t>(sections,p+4),nf=read<uint16_t>(sections,p+12);
        check(s.faces.size()+nf<=200000);
        for(size_t j=0;j<nf;++j)s.faces.push_back(tri16(indices,2*first+6*j));
    }
    adjust(out,std::move(s),positions,log);
}

std::vector<std::string> readNames(View data) {
    UnrealCursor c{data,read<unsigned>(data,16)};
    auto count=read<unsigned>(data,12);
    check(count<=500000);
    std::vector<std::string> result;
    for(unsigned i=0;i<count;++i) {
        int len=c.index();
        check(len && len>=-4096 && len<=4096);
        auto name=c.take(len>0?len:-len*2);
        check(!name.back());
        result.emplace_back(reinterpret_cast<const char*>(name.data()),len>0?len-1:0);
        c.take(4);
    }
    return result;
}
}
void unrealPackage(Bytes& data,Report& log) {
    check(read<unsigned>(data,0)==0x9e2a83c1);
    unsigned version=read<uint16_t>(data,4);
    check((version>=66 && version<=69) || (version>=112 && version<=128));
    auto names=readNames(data);
    auto imports=read<unsigned>(data,28),exports=read<unsigned>(data,20);
    check(imports<=500000 && exports<=500000);
    UnrealCursor in{data,read<unsigned>(data,32)},objects{data,read<unsigned>(data,24)};
    std::vector<unsigned> classes{0};
    for(unsigned i=0;i<imports;++i) {
        in.index();in.index();in.take(4);
        classes.push_back(in.count(500000));
    }
    size_t workload=0;
    for(unsigned i=0;i<exports;++i) {
        int type=objects.index();
        objects.index();objects.take(4);objects.index();objects.take(4);
        size_t size=objects.count(unsigned(data.size()));
        if(!size)continue;
        size_t start=objects.count(unsigned(data.size()));
        check(start+size<=data.size());
        if(type>=0 || size_t(-type)>=classes.size())continue;
        auto& kind=names.at(classes[-type]);
        if(kind!="Mesh" && kind!="LodMesh" && kind!="StaticMesh")continue;
        workload+=size;
        check(workload<=data.size());
        UnrealCursor c{slice(data,0,start+size),start};
        try {
            // Экспорты с пользовательскими полями требуют отдельного описания сериализации.
            if(names.at(c.count(500000))!="None")continue;
            c.take(41);
            if(version>=112 && kind=="StaticMesh")staticMesh(data,c,log);
            if(version<70 && kind!="StaticMesh")unrealFrames(data,c,kind=="LodMesh",log);
        } catch(const std::invalid_argument&) {
            // Все записи в модель происходят только после проверки потоков.
            continue;
        }
    }
}
}
