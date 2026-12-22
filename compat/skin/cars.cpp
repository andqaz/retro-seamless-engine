/**
 * Модели автомобилей EA. Читает FCE3/4 и статьи автомобильных CRP,
 * не меняя физику, трассы, индексы и таблицы повреждений.
 */
#include "legacy.hpp"

namespace rse::skin {
namespace {
size_t word(View data,size_t pos){return read<unsigned>(data,pos);}

void fce(Bytes& out,Report& report) {
    bool fourth=word(out,0)==0x101014;
    size_t h=fourth?8248:7940,base=fourth?4:0,parts=fourth?284:248;
    size_t nv=word(out,base+8),nf=word(out,base+4),count=word(out,parts);
    size_t points=h+word(out,base+16),faces=h+word(out,base+24);
    check(count && count<=64 && nv<=100000 && nf<=200000 && points+nv*12<=faces);
    slice(out,faces,nf*56);
    for(size_t i=0;i<count;++i) {
        size_t p=parts+772+i*4;
        auto first=word(out,p),n=word(out,p+256),tri=word(out,p+512),num=word(out,p+768);
        check(first+n<=nv && tri+num<=nf);
        Surface s;
        for(size_t j=0;j<num;++j)s.faces.push_back(read<Tri>(out,faces+56*(tri+j)+4));
        std::vector<size_t> pos;
        for(size_t j=0;j<n;++j)pos.push_back(points+(first+j)*12);
        if(!adjust(out,std::move(s),pos,report) || !fourth)continue;
        auto& rec=report.back();
        // Одинаковый сдвиг сохраняет вектор деформации кузова при повреждении.
        for(auto fieldOffset:{44,52}) {
            auto dest=h+word(out,fieldOffset);
            check(dest>=faces+nf*56 && dest+nv*12<=out.size());
            for(size_t j=0;j<n;++j) {
                auto at=dest+12*(first+j);
                auto delta=rec.after.mesh.points[j]-rec.before.points[j];
                put(out,at,read<Vec>(out,at)+delta);
            }
        }
    }
}

void primitives(View stream,size_t count,Surface& mesh) {
    if(read<uint16_t>(stream,0)!=3 || count%3 || count>600000)return;
    auto rows=word(stream,40),tables=word(stream,44);
    check(rows<=64 && tables<=8);
    auto base=48+16*rows+8*tables;
    for(size_t j=0;j<rows;++j) {
        size_t p=48+16*j;
        if(read<uint16_t>(stream,p+10)!=0)continue;
        auto first=word(stream,p+4);
        auto index=read<uint16_t>(stream,p+14);
        check(first%16==0 && (index<tables || index==65535));
        check(mesh.faces.size()+count/3<=200000);
        for(size_t k=0;k<count;k+=3) {
            Tri t{};
            for(unsigned v=0;v<3;++v) {
                auto id=index==65535?k+v:read<uint8_t>(stream,base+index*count+k+v);
                t[v]=unsigned(first/16+id);
            }
            mesh.faces.push_back(t);
        }
        return;
    }
}

void crp(Bytes& out,Report& report) {
    check(word(out,0)==0x43617220 && word(out,12)==1);
    auto articles=word(out,4)>>5;
    check(articles && articles<=4096);
    size_t previous=16*(1+articles+word(out,8));
    for(size_t a=16;a<=articles*16;a+=16) {
        check(word(out,a)==0x41727469);
        auto parts=word(out,a+8),start=a+word(out,a+12)*16;
        check(start>=previous && parts<=16384 && start+16*parts<=out.size());
        previous=start+16*parts;
        std::map<unsigned,Surface> lod;
        std::vector<size_t> vertices;
        for(size_t p=start;p<previous;p+=16) {
            auto kind=read<uint16_t>(out,p+2);
            if(kind==0x7674)vertices.push_back(p);
            if(kind==0x7072) {
                auto stream=slice(out,p+word(out,p+12),word(out,p+4)>>8);
                primitives(stream,word(out,p+8),lod[read<uint16_t>(out,p)>>12]);
            }
        }
        for(auto p:vertices) {
            auto level=read<uint16_t>(out,p)&15;
            if(!lod.contains(level))continue;
            auto count=word(out,p+8),at=p+word(out,p+12);
            check(count<=100000 && count*16==(word(out,p+4)>>8) && at>=previous);
            slice(out,at,count*16);
            std::vector<size_t> positions;
            for(size_t i=0;i<count;++i)positions.push_back(at+i*16);
            adjust(out,lod.at(level),positions,report);
        }
    }
}
}
Bytes carModel(View data,Report& log) {
    bool packed=data.size()>=2 && (data[0]==16 || data[0]==17) && data[1]==251;
    Bytes out=packed?unpackCar(data):Bytes(data.begin(),data.end());
    if(word(out,0)==0x43617220)crp(out,log);
    else if(!packed)fce(out,log);
    if(!packed || log.empty())return out;
    auto encoded=packCar(out);
    check(unpackCar(encoded)==out);
    return encoded;
}
}
