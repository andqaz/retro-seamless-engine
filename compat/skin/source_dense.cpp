/**
 * Уточнение одноуровневых сеток Studio Source. Пересчитывает индексы
 * DX90, смещения MDL и потоки VVD согласованно. Неподдерживаемая группа
 * остаётся в прежней топологии, ошибка отменяет замену всего комплекта.
 */
#include "catalog.hpp"

namespace rse::skin {
namespace {
unsigned num(View b,size_t p){return read<unsigned>(b,p);}
struct Streams {
    Bytes vertices,tangents;
    unsigned size() const {return unsigned(vertices.size()/48);}
    void add(View data,unsigned first,unsigned count) {
        extend(vertices,slice(data,num(data,56)+48ull*first,48ull*count));
        extend(tangents,slice(data,num(data,60)+16ull*first,16ull*count));
    }

    // Обе стороны ребра имеют одинаковую привязку, включая палитру группы.
    void midpoint(size_t base,unsigned a,unsigned b,Vec p) {
        const auto left=48*(base+a),right=48*(base+b),dest=vertices.size();
        auto normal=unit(read<Vec>(vertices,left+28)+read<Vec>(vertices,right+28));
        auto axis=read<Vec>(tangents,(base+a)*16)+read<Vec>(tangents,(base+b)*16);
        axis=unit(axis-normal*dot(axis,normal));
        if(length(normal)<.99f || length(axis)<.99f) {
            normal=read<Vec>(vertices,left+28);
            axis=read<Vec>(tangents,(base+a)*16);
        }
        auto weights=read<std::array<uint8_t,16>>(vertices,left);
        append(vertices,weights);
        append(vertices,p);
        append(vertices,normal);
        for(auto j:{40,44})append(vertices,(read<float>(vertices,left+j)+read<float>(vertices,right+j))*.5f);
        check(vertices.size()==dest+48);
        append(tangents,axis);
        append(tangents,read<float>(tangents,(base+a)*16+12));
    }
};

void expandGroup(Streams& streams,Bytes& vtx,size_t group,unsigned count) {
    if(num(vtx,group+16)!=1 || count<4 || count>8192)return;
    auto strip=group+num(vtx,group+20);
    auto nv=num(vtx,group),ni=num(vtx,group+8);
    if(nv!=count || ni>32000 || ni%3 || num(vtx,strip)!=ni || num(vtx,strip+4) ||
       num(vtx,strip+8)!=nv || num(vtx,strip+12) || read<uint8_t>(vtx,strip+18)!=1)return;
    auto base=streams.size()-count;
    auto verts=group+num(vtx,group+4),idx=group+num(vtx,group+12);
    Surface mesh;
    std::vector<unsigned> slot(count,UINT_MAX);
    std::map<std::array<uint8_t,16>,unsigned> keys;
    for(unsigned i=0;i<count;++i) {
        auto local=read<uint16_t>(vtx,verts+i*9+4);
        if(local>=count || slot[local]!=UINT_MAX)return;
        slot[local]=i;
        auto at=48ull*(base+i);
        auto key=read<std::array<uint8_t,16>>(streams.vertices,at);
        mesh.weights.push_back(keys.try_emplace(key,unsigned(keys.size())).first->second);
        mesh.points.push_back(read<Vec>(streams.vertices,at+16));
    }
    for(unsigned i=0;i<ni;i+=3) {
        Tri face{};
        for(unsigned j=0;j<3;++j) {
            auto k=read<uint16_t>(vtx,idx+2*(i+j));
            check(k<count);
            face[j]=read<uint16_t>(vtx,verts+9*k+4);
        }
        mesh.faces.push_back(face);
    }
    auto r=smooth(mesh,std::min<unsigned>(ni/2,10000-count));
    if(!r.moved || r.edges.empty() || r.mesh.faces.size()>20000)return;
    Bytes records;
    extend(records,slice(vtx,verts,nv*9));
    for(auto [a,b]:r.edges) {
        if(mesh.weights[a]!=mesh.weights[b])return;
        auto one=read<std::array<uint8_t,9>>(records,slot[a]*9);
        auto two=read<std::array<uint8_t,9>>(records,slot[b]*9);
        one[4]=two[4];one[5]=two[5];
        if(one!=two)return;
        auto at=records.size();
        append(records,one);
        put(records,at+4,uint16_t(slot.size()));
        slot.push_back(unsigned(at/9));
    }
    for(size_t i=0;i<r.edges.size();++i) {
        auto [a,b]=r.edges[i];
        streams.midpoint(base,a,b,r.mesh.points[count+i]);
    }
    field(vtx,group,slot.size());
    field(vtx,group+4,vtx.size()-group);
    extend(vtx,records);
    field(vtx,group+8,r.mesh.faces.size()*3);
    field(vtx,group+12,vtx.size()-group);
    field(vtx,strip,r.mesh.faces.size()*3);
    field(vtx,strip+8,slot.size());
    for(auto f:r.mesh.faces)for(auto j:f)append(vtx,uint16_t(slot.at(j)));
}
}

/// Вызывается после проверки тройки в smoothSource. Возвращает число новых вершин.
unsigned densifySource(Bytes& mdl,Bytes& vtx,Bytes& vvd) {
    Streams streams;
    unsigned cursor=0;
    size_t body=num(mdl,236),vb=num(vtx,32);
    for(unsigned b=0;b<num(mdl,232);++b,body+=16,vb+=8) {
        auto model=body+num(mdl,body+12),vm=vb+num(vtx,vb+4);
        for(unsigned m=0;m<num(mdl,body+4);++m,model+=148,vm+=8) {
            auto meshes=num(mdl,model+72);
            if(!meshes)continue;
            check(num(mdl,model+84)==cursor*48 && num(mdl,model+88)==cursor*16);
            auto previous=cursor,base=streams.size();
            auto part=model+num(mdl,model+76),lod=vm+num(vtx,vm+4),vp=lod+num(vtx,lod+4);
            for(unsigned j=0;j<meshes;++j,part+=116,vp+=9) {
                auto count=num(mdl,part+8),start=streams.size();
                check(num(mdl,part+12)==cursor-previous && !num(mdl,part+16));
                streams.add(vvd,cursor,count);
                if(num(vtx,vp)==1)expandGroup(streams,vtx,vp+num(vtx,vp+4),count);
                auto now=streams.size()-start;
                field(mdl,part+8,now);field(mdl,part+12,start-base);
                for(int k=0;k<8;++k)field(mdl,part+52+k*4,now);
                cursor+=count;
            }
            check(cursor-previous==num(mdl,model+80));
            field(mdl,model+80,streams.size()-base);
            field(mdl,model+84,base*48);
            field(mdl,model+88,base*16);
        }
    }
    check(cursor==num(vvd,16) && streams.size()<=65535 && num(vvd,56)==64);
    if(streams.size()==cursor)return 0;
    vvd.resize(64);
    for(int i=0;i<8;++i)field(vvd,16+i*4,streams.size());
    extend(vvd,streams.vertices);
    field(vvd,60,vvd.size());
    extend(vvd,streams.tangents);
    return streams.size()-cursor;
}
}
