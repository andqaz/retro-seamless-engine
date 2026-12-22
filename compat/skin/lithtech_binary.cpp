/**
 * Потоковые геометрические данные PC LithTech LTB и каталог ресурсов REZ.
 * Для REZ используются только диапазоны данных, пользовательские пути
 * из архива не участвуют в создании файлов на диске.
 */
#include "legacy.hpp"
#include <bit>

namespace rse::skin {
namespace {
void rigid(Bytes& out,size_t& pos,Report& log) {
    size_t nv=read<unsigned>(out,pos),nf=read<unsigned>(out,pos+4);
    check(nv && nv<=65535 && nf && nf<=100000);
    auto masks=read<std::array<unsigned,4>>(out,pos+16);
    pos+=36;
    std::vector<size_t> vertices;
    for(unsigned mask:masks) {
        check(!(mask&~0x1f7u));
        size_t stride=12*std::popcount(mask&3u)+4*std::popcount(mask&4u)+
            8*std::popcount(mask&240u)+24*std::popcount(mask&256u);
        slice(out,pos,nv*stride);
        if(mask&1) {
            check(vertices.empty());
            for(size_t i=0;i<nv;++i)vertices.push_back(pos+i*stride);
        }
        pos+=nv*stride;
    }
    Surface mesh;
    for(size_t i=0;i<nf;++i,pos+=6)mesh.faces.push_back(tri16(out,pos));
    adjust(out,std::move(mesh),vertices,log);
}

void skipName(View data,size_t& pos) {
    size_t begin=pos;
    while(pos<data.size() && data[pos])++pos;
    check(pos<data.size() && pos-begin<=4096);
    ++pos;
}

struct Directory {
    std::map<size_t,size_t> ranges;
    Catalog assets;
    void claim(size_t start,size_t size) {
        if(!size)return;
        auto next=ranges.lower_bound(start);
        check(start>=168 && ranges.size()<300000 &&
            (next==ranges.end() || next->first>=start+size) &&
            (next==ranges.begin() || std::prev(next)->second<=start));
        ranges.emplace(start,start+size);
    }
};

void directory(Directory& tree,const fs::path& file,View bytes,size_t start,size_t length,unsigned depth) {
    check(depth<32);
    tree.claim(start,length);
    auto entries=slice(bytes,start,length);
    size_t pos=0;
    while(pos<length) {
        auto kind=read<unsigned>(entries,pos);
        size_t off=read<unsigned>(entries,pos+4),size=read<unsigned>(entries,pos+8);
        slice(bytes,off,size);
        if(kind==1) {
            pos+=16;
            skipName(entries,pos);
            directory(tree,file,bytes,off,size,depth+1);
            continue;
        }
        check(kind==0);
        tree.claim(off,size);
        auto type=read<unsigned>(entries,pos+20)|0x202020;
        auto keys=read<unsigned>(entries,pos+24);
        pos+=28;
        skipName(entries,pos);
        skipName(entries,pos);
        pos+=4ull*keys;
        check(pos<=length);
        if(!size || size>64u<<20 || (type!=0x616263 && type!=0x6c7462))continue;
        auto leaf=std::to_string(off)+(type==0x616263?".abc":".ltb");
        tree.assets.emplace(leaf,Asset{file,off,size});
    }
}
}

void indexRez(View bytes,const fs::path& file,const fs::path& relative,Catalog& catalog) {
    check(read<unsigned>(bytes,127)==1);
    Directory tree;
    directory(tree,file,bytes,read<unsigned>(bytes,131),read<unsigned>(bytes,135),0);
    auto folder=relative.parent_path()/(relative.filename().wstring()+L".rse");
    for(const auto& [name,item]:tree.assets) {
        auto [it,ok]=catalog.emplace(folder/name,item);
        if(!ok)it->second.ambiguous=true;
    }
}

void lithBinary(Bytes& data,Report& log) {
    check(read<unsigned>(data,0)==0x90001);
    auto version=read<unsigned>(data,20);
    check(version>=23 && version<=25);
    size_t pos=90+read<uint16_t>(data,84);
    size_t boxes=read<unsigned>(data,pos);
    pos+=4+boxes*(version==23?64:68);
    auto pieces=read<unsigned>(data,pos);
    pos+=4;
    check(pieces<=4096);
    for(unsigned i=0;i<pieces;++i) {
        pos+=2+read<uint16_t>(data,pos);
        auto lods=read<unsigned>(data,pos);
        check(lods<=64);
        pos+=12+4*lods;
        for(unsigned j=0;j<lods;++j) {
            check(read<unsigned>(data,pos+25)==4);
            pos+=33;
            rigid(data,pos,log);
            pos+=1+read<uint8_t>(data,pos);
            check(pos<=data.size());
        }
    }
}
}
