/**
 * Конвертер копий BSP30 для одиночного мода GoldSrc. Меняет только
 * графические грани видимых объектов и ссылки на них. Исходные
 * плоскости BSP, коллизии, сущности, PVS и номера моделей сохраняются.
 */
#include "brush_rims.hpp"
#include <set>
namespace rse::skin {
namespace {
using namespace brush;
enum Lump {Entities,Planes,Textures,Vertices,Visibility,Nodes,Texinfo,Faces,
           Lighting,Clipnodes,Leaves,Marks,Edges,Surfedges,Models,Count};
struct Face30 {
    uint16_t plane,side;
    int first;
    uint16_t count,texture;
    uint8_t styles[4];
    int light;
};
static_assert(sizeof(Face30)==20);
using Pair=std::array<uint16_t,2>;
uint16_t narrow(size_t n){check(n<65535);return uint16_t(n);}
struct Bounds {
    int low[2]{999999,999999},high[2]{-999999,-999999};
    int width()const{return high[0]-low[0]+1;}
    int height()const{return high[1]-low[1]+1;}
};
struct Map {
    Bytes data[Count];
    std::vector<Face30> original;
    std::vector<std::vector<Polygon>> patches;
    std::map<std::array<float,3>,uint16_t> added;
    Polygon polygon(Face30 f)const{
        check(f.first>=0 && f.count>=3 && f.count<=512);
        Polygon p;
        for(unsigned i=0;i<f.count;i++){
            int edge=read<int>(data[Surfedges],(size_t(f.first)+i)*4);
            check(edge!=INT_MIN);
            auto index=read<Pair>(data[Edges],size_t(std::abs(edge))*4)[edge<0];
            auto v=read<Vec>(data[Vertices],index*12);
            check(length(v)<1e5f);
            p.push_back(v);
        }
        return p;
    }
    uint16_t vertex(Vec p){
        auto [it,created]=added.try_emplace({p.x,p.y,p.z},narrow(data[Vertices].size()/12));
        if(created)append(data[Vertices],p);
        return it->second;
    }
    Bounds bounds(Face30 f,const Polygon& p)const{
        Bounds b;
        for(int i=0;i<2;++i){
            auto t=read<std::array<float,4>>(data[Texinfo],f.texture*40+i*16);
            for(auto v:p) {
                double k=(double(t[0])*v.x+double(t[1])*v.y+double(t[2])*v.z+t[3])/16.;
                check(std::abs(k)<999999);
                b.low[i]=std::min(b.low[i],int(std::floor(k)));
                b.high[i]=std::max(b.high[i],int(std::ceil(k)));
            }
        }
        check(b.width()<=17 && b.height()<=17);
        return b;
    }
    // Каждая новая грань имеет собственное начало и шаг строки в атласе освещения.
    void lightmap(Face30& f,Bounds old,Bounds now){
        if(f.light<0)return;
        auto start=data[Lighting].size();
        size_t layer=0;
        for(auto style:f.styles){
            if(style==255)break;
            for(int y=now.low[1];y<=now.high[1];++y)for(int x=now.low[0];x<=now.high[0];++x){
                auto u=std::clamp(x,old.low[0],old.high[0])-old.low[0];
                auto v=std::clamp(y,old.low[1],old.high[1])-old.low[1];
                auto offset=f.light+3*((layer*old.height()+v)*old.width()+u);
                check(offset+3<=start);
                auto rgb=read<std::array<uint8_t,3>>(data[Lighting],offset);
                append(data[Lighting],rgb);
            }
            ++layer;
        }
        check(data[Lighting].size()<=2*1024*1024);
        f.light=int(start);
    }
    void emit(Face30 f,const Polygon& p,Bounds old) {
        lightmap(f,old,bounds(f,p));
        // У каждой полосы свой угол отсечения. Старая плоскость скрывала
        // часть округлой кромки при взгляде вдоль исходной боковой стенки.
        Vec normal=unit(cross(p[1]-p[0],p[2]-p[0]))*(f.side?1.f:-1.f);
        auto oldNormal=read<Vec>(data[Planes],f.plane*20);
        if(dot(oldNormal,normal)<.99999f){
            check(length(normal)>.95f && data[Planes].size()/20<32767);
            f.plane=narrow(data[Planes].size()/20);
            append(data[Planes],normal);
            append(data[Planes],dot(normal,p[0]));
            int axis=std::abs(normal.x)>std::abs(normal.y)?0:1;
            if(std::abs(normal.z)>std::max(std::abs(normal.x),std::abs(normal.y)))axis=2;
            append(data[Planes],3+axis);
        }
        f.first=int(data[Surfedges].size()/4);
        f.count=narrow(p.size());
        for(size_t j=0;j<p.size();++j) {
            auto a=vertex(p[j]),b=vertex(p[(j+1)%p.size()]);
            check(a!=b && data[Surfedges].size()/4<512000);
            append(data[Surfedges],int(data[Edges].size()/4));
            append(data[Edges],Pair{a,b});
        }
        append(data[Faces],f);
    }
    void remap(Lump block,size_t stride,size_t pos,const std::vector<unsigned>& index){
        auto& b=data[block];
        check(b.size()%stride==0);
        for(size_t i=pos;i<b.size();i+=stride) {
            auto [a,n]=read<Pair>(b,i);
            if(!n)continue;
            check(size_t(a)+n<index.size());
            put(b,i,Pair{narrow(index[a]),narrow(index[a+n]-index[a])});
        }
    }
    void rebuild(){
        data[Faces].clear();
        std::vector<unsigned> index;
        for(size_t i=0;i<original.size();++i){
            index.push_back(narrow(data[Faces].size()/20));
            auto f=original[i];
            if(patches[i].empty())append(data[Faces],f);
            else {
                auto old=bounds(f,polygon(f));
                for(auto& p:patches[i])emit(f,p,old);
            }
        }
        index.push_back(narrow(data[Faces].size()/20));
        remap(Nodes,24,20,index);
        for(size_t i=56;i<data[Models].size();i+=64){
            auto a=read<unsigned>(data[Models],i),n=read<unsigned>(data[Models],i+4);
            check(size_t(a)+n<index.size());
            field(data[Models],i,index[a]);field(data[Models],i+4,index[a+n]-index[a]);
        }
        Bytes next;
        std::vector<unsigned> marks;
        for(size_t i=0;i<data[Marks].size();i+=2) {
            marks.push_back(narrow(next.size()/2));
            auto a=read<uint16_t>(data[Marks],i);
            check(a<original.size());
            for(auto j=index[a];j<index[a+1];++j)append(next,narrow(j));
        }
        marks.push_back(narrow(next.size()/2));
        remap(Leaves,28,20,marks);
        data[Marks]=std::move(next);
    }
};
}
Bytes brushMap(View src,unsigned& before,unsigned& after){
    check(read<int>(src,0)==30);
    Map m;
    size_t total=0;
    for(int i=0;i<Count;i++){
        auto part=slice(src,read<unsigned>(src,4+8*i),read<unsigned>(src,8+8*i));
        total+=part.size();
        check(total<=src.size());
        extend(m.data[i],part);
    }
    check(m.data[Models].size()<=512*64 && m.data[Planes].size()%20==0 &&
          m.data[Vertices].size()%12==0 && m.data[Edges].size()%4==0 && m.data[Surfedges].size()%4==0);
    auto& f=m.data[Faces];
    check(f.size()%20==0 && f.size()/20<65535 && m.data[Models].size()%64==0);
    for(size_t i=0;i<f.size();i+=20)m.original.push_back(read<Face30>(f,i));
    m.patches.resize(m.original.size());
    std::string text(m.data[Entities].begin(),m.data[Entities].end());
    bool changed=false;
    for(size_t i=1;i<m.data[Models].size()/64;++i){
        auto pos=text.find("\"*"+std::to_string(i)+"\"");
        if(pos==text.npos)continue;
        auto begin=text.rfind('{',pos),end=text.find('}',pos);
        if(begin==text.npos || end==text.npos)continue;
        // Обрабатываем визуальные модели, исключая триггеры, воду и объёмы отсечения.
        auto entity=text.substr(begin,end-begin);
        auto tag=entity.find("\"classname\"");
        if(tag==entity.npos)continue;
        auto first=entity.find('"',tag+11);
        if(first==entity.npos)continue;
        auto type=entity.substr(first+1,entity.find('"',first+1)-first-1);
        static const std::set<std::string> visible{
            "func_wall","func_wall_toggle","func_pushable","func_breakable","func_rotating",
            "func_train","func_tracktrain","func_plat","func_platrot","func_conveyor",
            "func_door","func_door_rotating","func_button","func_rot_button","func_illusionary"
        };
        if(!visible.contains(type))continue;
        auto start=read<unsigned>(m.data[Models],i*64+56),count=read<unsigned>(m.data[Models],i*64+60);
        check(size_t(start)+count<=m.original.size());
        if(count<6 || count>512)continue;
        std::vector<Polygon> polys;
        for(unsigned j=start;j<start+count;++j)polys.push_back(m.polygon(m.original[j]));
        auto result=roundBrush(polys);
        for(unsigned j=0;j<count;++j)if(!result[j].empty()){
            m.patches[start+j]=std::move(result[j]);
            changed=true;
        }
    }
    if(!changed)return {};
    before=unsigned(m.original.size());
    m.rebuild();
    after=unsigned(m.data[Faces].size()/20);
    Bytes out(124);
    field(out,0,30);
    for(int i=0;i<Count;++i){
        while(out.size()%4)out.push_back(0);
        field(out,4+8*i,out.size());field(out,8+8*i,m.data[i].size());
        extend(out,m.data[i]);
    }
    return out;
}
}