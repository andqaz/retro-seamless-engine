/**
 * Чтение геометрии BSP29, IBSP38 и IBSP46 для пространственного света RSE.
 * Представления ссылаются на неизменяемую карту. Отсечения выполняются
 * по дереву мира без подмены коллизий и подвижных моделей.
 */
#pragma once
#include "../launcher/model_data.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace rse::bsp {
using mesh::Vec;
using mesh::View;
using mesh::Bytes;
using mesh::read;
using mesh::slice;
using mesh::check;

inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline bool valid(Vec v){return dot(v,v)<1.e10f;}

/// Прямоугольник карты света в координатах мира и номер управляемого слоя.
struct Patch {
    Vec origin,u,v,normal;
    size_t offset;
    unsigned w,h,stride,style;
};

/// Индексы секций разных форматов нормализуются один раз при загрузке.
class World {
    View bytes,planes,nodes,leaves;
    struct Node {Vec n;float dist;int next[2];};
    std::vector<Node> tree;
    std::vector<unsigned char> blocked;
    bool clear(int index,Vec a,Vec b,int budget,int& visits,Vec* hit=nullptr,Vec* normal=nullptr)const{
        if(index<0)return !blocked[~index];
        if(!budget || --visits<0)return false;
        const auto& node=tree[index];
        float x=dot(node.n,a)-node.dist,y=dot(node.n,b)-node.dist;
        int side=x<0;
        if(side==(y<0))return clear(node.next[side],a,b,budget-1,visits,hit,normal);
        Vec mid=a+(b-a)*(x/(x-y));
        if(!clear(node.next[side],a,mid,budget-1,visits,hit,normal))return false;
        if(hit && normal){
            *hit=mid;
            *normal=node.n*(side?-1.f:1.f);
        }
        return clear(node.next[1-side],mid,b,budget-1,visits,hit,normal);
    }
    void classic(){
        const bool q1=version==29;
        auto faces=lump(q1?7:6),info=lump(q1?6:5),verts=lump(q1?3:2);
        auto edges=lump(q1?12:11),indices=lump(q1?13:12);
        size_t stride=q1?40:76;
        for(size_t f=0;f+20<=faces.size();f+=20){
            int offset=read<int>(faces,f+16);
            if(offset<0)continue;
            size_t plane=size_t(read<uint16_t>(faces,f))*20;
            Vec n=read<Vec>(planes,plane);
            float distance=read<float>(planes,plane+12);
            size_t t=size_t(read<uint16_t>(faces,f+10))*stride;
            Vec s=read<Vec>(info,t),r=read<Vec>(info,t+16);
            float su=read<float>(info,t+12),sv=read<float>(info,t+28);
            float det=dot(s,cross(r,n));
            if(!valid(s)||!valid(r)||!valid(n)||!(std::abs(det)>1.e-6f))continue;
            unsigned count=read<uint16_t>(faces,f+8);
            check(count>=3 && count<=2048);
            size_t first=size_t(read<uint32_t>(faces,f+4))*4;
            float lo=1.e9f,hi=-lo,bottom=lo,top=hi;
            for(unsigned j=0;j<count;++j){
                int edge=read<int>(indices,first+j*4);
                size_t at=size_t(std::abs(int64_t(edge)))*4+(edge<0?2:0);
                Vec p=read<Vec>(verts,size_t(read<uint16_t>(edges,at))*12);
                float x=(dot(p,s)+su)/16,y=(dot(p,r)+sv)/16;
                check(std::abs(x)<1.e6f && std::abs(y)<1.e6f);
                lo=std::min(lo,x);hi=std::max(hi,x);
                bottom=std::min(bottom,y);top=std::max(top,y);
            }
            lo=std::floor(lo);bottom=std::floor(bottom);
            unsigned w=unsigned(std::ceil(hi)-lo)+1,h=unsigned(std::ceil(top)-bottom)+1;
            if(w>256 || h>256)continue;
            Vec u=cross(r,n)*(1/det),v=cross(n,s)*(1/det);
            Vec origin=u*(lo*16-su)+v*(bottom*16-sv)+cross(s,r)*(distance/det);
            if(read<uint16_t>(faces,f+2))n=n*(-1);
            if(!valid(origin)||!valid(u)||!valid(v))continue;
            for(unsigned k=0;k<4 && faces[f+12+k]!=255;++k){
                size_t start=size_t(offset)/(q1?1:3)+k*w*h;
                if(start+w*h<=samples)patches.push_back({origin,u*16,v*16,n,start,w,h,w,faces[f+12+k]});
            }
        }
    }
    void arena(){
        auto faces=lump(13);
        for(size_t f=0;f+104<=faces.size();f+=104){
            int page=read<int>(faces,f+28);
            // У изогнутых патчей эти поля содержат границы, а не базис.
            if(page<0 || read<int>(faces,f+8)!=1)continue;
            unsigned x=read<unsigned>(faces,f+32),y=read<unsigned>(faces,f+36);
            unsigned w=read<unsigned>(faces,f+40),h=read<unsigned>(faces,f+44);
            if(x>=128||y>=128||!w||!h||w>128-x||h>128-y)continue;
            size_t at=size_t(page)*16384+y*128+x;
            check(at+(h-1)*128+w<=samples);
            Vec p=read<Vec>(faces,f+48),u=read<Vec>(faces,f+60);
            Vec v=read<Vec>(faces,f+72),n=read<Vec>(faces,f+84);
            if(valid(p)&&valid(u)&&valid(v)&&valid(n))patches.push_back({p,u,v,n,at,w,h,128,0});
        }
    }
public:
    int version{};
    size_t lightOffset{},samples{};
    std::vector<Patch> patches;
    /// Возвращает проверенную секцию карты или отклоняет повреждённый файл.
    View lump(unsigned id)const{
        size_t at=(version==29?4:8)+id*8;
        return slice(bytes,read<unsigned>(bytes,at),read<unsigned>(bytes,at+4));
    }
    /// Строит представление BSP и проверяет индексы узлов до трассировки.
    explicit World(View data):bytes(data){
        version=read<int>(data,0);
        if(version==0x50534249){version=read<int>(data,4);check(version==38||version==46);}
        else check(version==29);
        bool q1=version==29,q3=version==46;
        planes=lump(q3?2:1);nodes=lump(q3?3:q1?5:4);leaves=lump(q3?4:q1?10:8);
        auto light=lump(q3?14:q1?8:7);
        lightOffset=size_t(light.data()-bytes.data());samples=light.size()/(q1?1:3);
        const unsigned ls=q3?48:28,ns=q3?36:q1?24:28;
        check(nodes.size()>=ns && nodes.size()%ns==0 && leaves.size()%ls==0);
        for(size_t i=0;i<leaves.size();i+=ls){
            int type=read<int>(leaves,i);
            blocked.push_back(q3?type<0:q1?type==-2:(type&1)!=0);
        }
        for(size_t i=0;i<nodes.size();i+=ns){
            size_t p=size_t(read<unsigned>(nodes,i))*(q3?16:20);
            Node node{read<Vec>(planes,p),read<float>(planes,p+12),{}};
            check(valid(node.n)&&std::isfinite(node.dist));
            for(int j=0;j<2;++j){
                int child=q1?read<int16_t>(nodes,i+4+j*2):read<int>(nodes,i+4+j*4);
                check(child<0?size_t(~child)<blocked.size():size_t(child)<nodes.size()/ns);
                node.next[j]=child;
            }
            tree.push_back(node);
        }
        if(q3)arena();else classic();
    }
    /// Проверяет статическую видимость между точкой поверхности и лампой.
    /// Возвращает вход в первое непрозрачное пространство и нормаль к источнику.
    bool surface(Vec a,Vec b,Vec& hit,Vec& normal)const{
        int visits=512;
        normal={};
        return !clear(0,a,b,96,visits,&hit,&normal) && visits>0 && dot(normal,normal)>.9f;
    }
    bool visible(Vec a,Vec b)const{int visits=512;return clear(0,a,b,96,visits);}
};
}
