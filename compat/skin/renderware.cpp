/**
 * Чтение PC RenderWare DFF. В дереве Clump обрабатываются обычные
 * Geometry с единственной целью морфинга. Нативные потоки и Skin пропускаются.
 */
#include "legacy.hpp"
namespace rse::skin {
namespace {
template<class F> void chunks(View bytes,size_t start,size_t end,F fn) {
    while(start<end) {
        size_t size=read<unsigned>(bytes,start+4);
        check(start+12+size<=end);
        fn(read<unsigned>(bytes,start),start+12,start+12+size);
        start+=12+size;
    }
}
void geometry(Bytes& out,size_t start,size_t end,Report& log) {
    bool skin=false;
    size_t base=0,stop=0;
    chunks(out,start,end,[&](unsigned id,size_t p,size_t e) {
        if(id==1){check(!base);base=p;stop=e;}
        if(id==3)chunks(out,p,e,[&](unsigned type,size_t,size_t){if(type==0x116)skin=true;});
    });
    if(!base || skin)return;
    auto part=slice(out,base,stop-base);
    auto flags=read<unsigned>(part,0),nf=read<unsigned>(part,4),nv=read<unsigned>(part,8);
    if((flags&0x1000000) || read<unsigned>(part,12)!=1 || !nf)return;
    check(nf<=200000 && nv && nv<=65535);
    auto lib=read<unsigned>(out,base-4);
    auto version=lib>>16?0x30000+((lib>>14)&0x3ff00)+((lib>>16)&63):lib<<8;
    unsigned uv=(flags>>16)&255;
    if(!uv)uv=(flags&128)?2:((flags&4)?1:0);
    check(uv<=8);
    size_t p=16+(version<0x34000?12:0)+nv*(uv*8+((flags&8)?4:0));
    Surface mesh;
    for(unsigned i=0;i<nf;++i,p+=8)
        mesh.faces.push_back({read<uint16_t>(part,p+2),read<uint16_t>(part,p),read<uint16_t>(part,p+6)});
    if(!read<unsigned>(part,p+16))return;
    bool normals=read<unsigned>(part,p+20)!=0;
    p+=24;
    check(p+nv*(normals?24:12)==part.size());
    std::vector<size_t> offsets;
    for(size_t i=0;i<nv;++i)offsets.push_back(base+p+i*12);
    adjust(out,std::move(mesh),offsets,log);
}
}
void renderWare(Bytes& data,Report& log) {
    chunks(data,0,data.size(),[&](unsigned id,size_t p,size_t end) {
        if(id==15)geometry(data,p,end,log);
        if(id!=16)return;
        chunks(data,p,end,[&](unsigned kind,size_t a,size_t b) {
            if(kind==15)geometry(data,a,b,log);
            if(kind==26)chunks(data,a,b,[&](unsigned type,size_t left,size_t right){
                if(type==15)geometry(data,left,right,log);
            });
        });
    });
}
}
