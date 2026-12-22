/**
 * Чтение секционных моделей LithTech ABC 9–13. Изменяет только вершины
 * жёстких фрагментов, не перезаписывает анимации и матрицы скелета.
 */
#include "legacy.hpp"
namespace rse::skin {
namespace {
std::string_view text(View data,size_t& pos) {
    auto n=read<uint16_t>(data,pos);
    auto bytes=slice(data,pos+2,n);
    pos+=2+n;
    return {reinterpret_cast<const char*>(bytes.data()),n};
}

void level(Bytes& out,View data,size_t& pos,unsigned bones,Report& log) {
    auto nf=read<unsigned>(data,pos);
    pos+=4;
    check(nf<=100000);
    Surface s;
    for(unsigned i=0;i<nf;++i,pos+=30)
        s.faces.push_back({read<uint16_t>(data,pos+8),read<uint16_t>(data,pos+18),read<uint16_t>(data,pos+28)});
    auto nv=read<unsigned>(data,pos);
    pos+=4;
    check(nv<=65535);
    std::vector<size_t> positions;
    for(unsigned i=0;i<nv;++i) {
        auto count=read<uint16_t>(data,pos);
        check(count && count<=64);
        pos+=4;
        float sum=0;
        for(unsigned k=0;k<count;++k) {
            check(read<unsigned>(data,pos+20*k)<bones);
            auto w=read<float>(data,pos+20*k+16);
            check(w>=0 && w<=1.001f);
            sum+=w;
        }
        check(std::abs(sum-1)<.01f);
        positions.push_back(pos+4);
        s.weights.push_back(count==1?read<unsigned>(data,pos):bones+i);
        pos+=count*20+24;
        check(pos<=data.size());
    }
    // Позиции в пространстве кости и координаты привязки меняются совместно.
    Surface bind=s;
    std::vector<size_t> world;
    size_t offset=pos;
    for(size_t i=0;i<nv;++i) {
        auto next=i+1<nv?positions[i+1]-8:offset;
        world.push_back(next-24);
    }
    auto old=log.size();
    adjust(out,std::move(s),positions,log);
    if(old==log.size())return;
    auto& r=log.back();
    for(auto p:world)bind.points.push_back(read<Vec>(out,p));
    for(size_t i=0;i<nv;++i) {
        if(bind.weights[i]>=bones)continue;
        // Вектор в локальных координатах кости нельзя переносить без поворота.
        // Те же веса линейной коррекции вычисляются в пространстве привязки.
        check(length(bind.points[i])<1e6f);
    }
    auto dst=smooth(bind,0).mesh;
    check(stablePose(bind,dst));
    for(size_t i=0;i<nv;++i)if(bind.weights[i]<bones &&
        length(r.after.mesh.points[i]-r.before.points[i])>0)put(out,world[i],dst.points[i]);
}
}

void lithTech(Bytes& data,Report& log) {
    size_t pos=0;
    unsigned version=0,bones=0,lods=0;
    for(unsigned section=0;section<128;++section) {
        auto name=text(data,pos);
        auto next=read<unsigned>(data,pos);
        pos+=4;
        auto end=next==UINT_MAX?data.size():size_t(next);
        check(end>=pos && end<=data.size());
        View view=slice(data,0,end);
        if(name=="Header") {
            version=read<unsigned>(view,pos);
            bones=read<unsigned>(view,pos+12);
            lods=read<unsigned>(view,pos+36);
            check(version>=9 && version<=13 && bones && bones<=4096 && lods && lods<=32);
        } else if(name=="Pieces") {
            auto pieces=read<unsigned>(view,pos+4);
            check(version && pieces<=4096);
            pos+=8;
            for(unsigned i=0;i<pieces;++i) {
                pos+=version>9?16:12;
                text(view,pos);
                for(unsigned j=0;j<lods;++j)level(data,view,pos,bones,log);
            }
            check(pos==end);
            return;
        }
        if(next==UINT_MAX)break;
        pos=next;
    }
}
}
