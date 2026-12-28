/**
 * Распознавание выпуклых полос BSP30 без записи в карту. Сопоставляет
 * противоположные рёбра соседних четырёхугольников в пределах одной кистевой модели.
 */
#pragma once
#include "curve_gate.hpp"
#include "floor_shadow.hpp"
#include <unordered_map>
namespace rse::studio::bsp {
struct ArcPatch {
    Point a,b,span,normal;
    float rise;
    Point taper{};
    // Для замкнутого профиля храним косинусы поворотов у начала и конца хорды.
    float left{},right{};
};
class BrushCurves {
    struct Panel {
        std::array<Point,4> p;
        std::array<unsigned,4> edges;
        Point normal,center;
    };
    std::vector<Panel> panels;
    std::unordered_map<unsigned,int> owners;
    // В Т-образном стыке одна длинная сторона граничит с несколькими
    // короткими. Учитываем только полностью покрытые цепочки одной кривизны.
    std::unordered_map<unsigned,std::vector<unsigned>> splits;
    std::unordered_multimap<unsigned,int> segments;
    static float length(Point p){return std::sqrt(dot(p,p));}
    /// При пересечении исключает поперечные перегородки. Если подходят
    /// две разные поверхности, оставляет исходный стык без изменений.
    float continuation(int index,int side,float width)const{
        const auto& f=panels[index];
        auto axis=f.p[(side+1)%4]-f.p[side];
        float span=length(axis);
        if(span<1)return 0;
        axis=axis*(1.f/span);
        Point chosen{};
        float cosine=0;
        auto match=[&](unsigned segment){
            auto range=segments.equal_range(segment);
            bool covered=false;
            for(auto it=range.first;it!=range.second;++it){
                if(it->second==index)continue;
                const auto& g=panels[it->second];
                float c=dot(f.normal,g.normal);
                auto d=g.center-f.center;
                if(c<=.26f || c>=.993f || dot(d,f.normal)>=-.025f*width ||
                   dot(d,g.normal)<=.025f*width || std::abs(dot(axis,g.normal))>.01f)continue;
                float step=2.f*length(d-axis*dot(d,axis))/std::sqrt(2.f+2.f*c);
                if(step<.68f*width || step>1.38f*width)continue;
                if(cosine && dot(chosen,g.normal)<.999f)return false;
                chosen=g.normal;
                cosine=c;
                covered=true;
            }
            return covered;
        };
        auto key=f.edges[side];
        auto split=splits.find(key);
        if(split==splits.end())return match(key)?cosine:0;
        for(auto piece:split->second)if(!match(piece))return 0;
        return cosine;
    }
    /// Четыре фаски с общими угловыми швами окружают плоскую крышку.
    /// На цилиндре соседние полосы не образуют такой контур вокруг грани.
    std::vector<bool> framedPanels()const{
        std::vector<bool> flat(panels.size());
        for(int i=0;i<int(panels.size());++i){
            const auto& panel=panels[i];
            std::array<int,4> border{};
            bool complete=true;
            for(int j=0;j<4;++j){
                int owner=owners.at(panel.edges[j]);
                if(owner>=0 || owner==INT_MIN){complete=false;break;}
                int neighbor=-owner-1-i;
                const auto& bevel=panels[neighbor];
                float c=dot(panel.normal,bevel.normal);
                if(c<.15f || c>.98f || dot(bevel.center-panel.center,panel.normal)>=0){
                    complete=false;
                    break;
                }
                border[j]=neighbor;
            }
            if(!complete)continue;
            for(int j=0;j<4;++j){
                const auto& adjacent=panels[border[(j+1)%4]].edges;
                bool seam=false;
                for(auto side:panels[border[j]].edges)
                    if(std::find(adjacent.begin(),adjacent.end(),side)!=adjacent.end())seam=true;
                if(!seam){complete=false;break;}
            }
            if(!complete)continue;
            flat[i]=true;
            for(auto neighbor:border)flat[neighbor]=true;
        }
        return flat;
    }
    /// Обходит контур поперёк оси цилиндра. Только замкнутое кольцо
    /// допускает неодинаковые углы и перенос света через границы граней.
    bool ring(int start,int edge)const{
        int index=start;
        auto axis=panels[start].p[(edge+1)%4]-panels[start].p[edge];
        float size=length(axis);
        for(int step=1;step<=32;++step){
            const auto& f=panels[index];
            unsigned side=f.edges[edge];
            int owner=owners.at(side);
            if(owner>=0 || owner==INT_MIN)return false;
            int next=-owner-1-index;
            const auto& g=panels[next];
            float c=dot(f.normal,g.normal);
            if(c<.35f || c>.993f || dot(g.center-f.center,f.normal)>=0)return false;
            if(next==start)return step>=6;
            int shared=0;
            while(shared<4 && g.edges[shared]!=side)++shared;
            if(shared==4)return false;
            edge=(shared+2)%4;
            auto line=g.p[(edge+1)%4]-g.p[edge];
            if(std::abs(dot(axis,line))<.999f*size*length(line) ||
               std::abs(length(line)-size)>.005f*size)return false;
            index=next;
        }
        return false;
    }
public:
    /// Сводит разбитые редактором прямые стороны к четырём углам.
    /// Смежность подтверждается парой исходных вершин всей стороны.
    void addFace(const std::vector<Point>& polygon,const unsigned short* ids,Point normal){
        size_t n=polygon.size();
        if(n<4)return;
        std::array<size_t,4> corners{};
        size_t count=0;
        for(size_t i=0;i<n;++i){
            if(n>4){
                auto a=polygon[i]-polygon[(i+n-1)%n],b=polygon[(i+1)%n]-polygon[i];
                if(dot(a,b)>0 && length(cross(a,b))<.001f*length(a)*length(b))continue;
            }
            if(count==4)return;
            corners[count++]=i;
        }
        if(count!=4)return;
        std::array<unsigned,4> sides{};
        for(size_t i=0;i<4;++i){
            unsigned a=ids[corners[i]],b=ids[corners[(i+1)%4]];
            sides[i]=(std::min(a,b)<<16)|std::max(a,b);
        }
        int index=int(panels.size());
        if(n==4)add(polygon,sides,normal);
        else add({polygon[corners[0]],polygon[corners[1]],polygon[corners[2]],polygon[corners[3]]},sides,normal);
        if(n==4 || int(panels.size())==index)return;
        for(size_t i=0;i<4;++i){
            size_t last=corners[(i+1)%4];
            if((corners[i]+1)%n==last)continue;
            auto& chain=splits[sides[i]];
            bool record=chain.empty();
            for(size_t at=corners[i];at!=last;at=(at+1)%n){
                unsigned a=ids[at],b=ids[(at+1)%n];
                unsigned piece=(std::min(a,b)<<16)|std::max(a,b);
                segments.emplace(piece,index);
                if(record)chain.push_back(piece);
            }
        }
    }
    /// Собирает прямоугольные и сужающиеся панели с ненулевой площадью.
    void add(const std::vector<Point>& p,std::array<unsigned,4> sides,Point normal){
        if(p.size()!=4)return;
        auto u=p[1]-p[0],v=p[3]-p[0];
        if(length(u)<1 || length(v)<1 || std::abs(dot(u,v))>.65f*length(u)*length(v))return;
        auto index=int(panels.size());
        panels.push_back({{p[0],p[1],p[2],p[3]},sides,normal,(p[0]+p[1]+p[2]+p[3])*.25f});
        for(auto side:sides){
            segments.emplace(side,index);
            auto [it,first]=owners.emplace(side,index);
            if(!first)it->second=it->second<0?INT_MIN:-(1+it->second+index);
        }
    }
    /// Подтверждает дугу по двум соседям. Одиночная фаска и углы 90° исключены.
    void finish(std::vector<ArcPatch>& out)const{
        const auto flat=framedPanels();
        for(int i=0;i<int(panels.size());i++){
            if(flat[i])continue;
            const auto& f=panels[i];
            for(int j=0;j<2;j++){
                auto a=f.p[j],b=f.p[j+1],span=f.p[(j+3)%4]-a;
                float width=length(b-a);
                auto top=f.p[(j+2)%4]-f.p[(j+3)%4];
                auto taper=top-(b-a);
                if(width<1 || width>96 || length(taper)>.55f*width ||
                   length(cross(top,b-a))>.035f*width*width || length(span)<1)continue;
                float cosines[2]{};
                for(int k=0;k<2;k++){
                    int side=(j+1+2*k)%4;
                    cosines[k]=continuation(i,side,width);
                    auto id=owners.at(f.edges[side]);
                    if(id>=0 || id==INT_MIN)continue;
                    const auto& g=panels[-id-1-i];
                    auto delta=g.center-f.center;
                    float c=dot(g.normal,f.normal);
                    if(!(c>.26f && c<.993f && dot(delta,f.normal)<-.025f*width))continue;
                    float travel=length(delta)*2.f/std::sqrt(2.f+2.f*c);
                    if(travel<.68f*width || travel>1.38f*width)continue;
                    cosines[k]=c;
                }
                if(!cosines[0] || !cosines[1])continue;
                bool closed=ring(i,(j+1)%4);
                if(!rse::curve::panel(cosines[0],cosines[1],length(taper)/width,closed))continue;
                float c=.5f*(cosines[0]+cosines[1]);
                float rise=.5f*width*std::sqrt((1-c)/(1+c))/(1.f+std::sqrt(2.f/(1+c)));
                if(rise>.025f && rise<6.f)out.push_back({a,b,span,f.normal,rise,taper,closed?cosines[1]:0.f,closed?cosines[0]:0.f});
                break;
            }
        }
    }
};
}
