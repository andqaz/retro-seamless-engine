/**
 * Читает дерево XBF v1 и передаёт совместимые участки общему ядру сглаживания.
 * Сохраняет локальные матрицы, материалы, покадровые данные и UV каждой грани.
 */
#include "catalog.hpp"

namespace rse::skin {
namespace {
struct FaceData { Tri indices; unsigned material, group; float uv[3][2]; };
static_assert(sizeof(FaceData)==44);

struct Reader {
    View data;
    Report& report;
    Bytes out;
    size_t pos{};
    // Лимит новых вершин общий для всего дерева деталей, включая дочерние узлы.
    size_t remaining=4096;
    View take(size_t n) {auto v=slice(data,pos,n);pos+=n;return v;}
    unsigned number(){return read<unsigned>(take(4),0);}
    void vertexAnimation() {
            size_t frames=number();
            int entries=int(number());
            size_t used=number();
            take(4*used);
            if(entries>=0)return;
            unsigned mode=number()>>16;
            size_t count=number();
            check(count==unsigned(-int64_t(entries)) && (mode==0 || mode==32768));
            take(count*8);
            if(mode)take(frames*4);
    }
    void objectAnimation() {
            size_t frames=size_t(number())+1;
            int count=int(number());
            if(count==-1)take(64*frames);
            else if(count==-2)take(48*frames);
            else if(count==-3)take(size_t(number())*48+frames*2);
            else {
                check(count>=0 && count<=100000);
                for(int i=0;i<count;++i) {
                    auto bits=number()>>16;
                    check(!(bits&0x8fff));
                    take((bits&4096?16:0)+(bits&8192?12:0)+(bits&16384?12:0));
                }
            }
    }
    void writeMesh(View vertices,View faces,View colors,View attributes,size_t header) {
        Surface src;
        std::vector<Vec> normals;
        for(size_t i=0;i<vertices.size();i+=24){
            auto vertex=read<Vertex>(vertices,i);
            src.points.push_back(vertex.point);
            check(length(vertex.normal)<100);
            normals.push_back(vertex.normal);
        }
        src.weights.resize(src.points.size());
        for(size_t i=0;i<faces.size();i+=44)src.faces.push_back(read<Tri>(faces,i));
        const auto cap=std::min(remaining,65535-src.points.size());
        auto result=qualityLevel==4?curved(src,cap):smooth(src,std::min(cap,src.faces.size()/8));
        remaining-=result.edges.size();
        auto& mesh=result.mesh;
        field(out,header,mesh.points.size());
        field(out,header+8,mesh.faces.size());
        for(auto [a,b]:result.edges)normals.push_back(unit(normals[a]+normals[b]));
        for(size_t i=0;i<mesh.points.size();++i)append(out,Vertex{mesh.points[i],normals[i]});
        for(size_t i=0;i<mesh.faces.size();++i) {
            auto old=read<FaceData>(faces,44ull*result.parent[i]);
            auto next=old;
            next.indices=mesh.faces[i];
            auto slot=[&](unsigned index){
                for(int j=0;j<3;++j)if(old.indices[j]==index)return j;
                throw std::invalid_argument("Invalid XBF edge");
            };
            // Индексы UV принадлежат треугольнику. По разные стороны шва они различны.
            if(next.indices!=old.indices)for(int j=0;j<3;++j) {
                auto v=next.indices[j];
                auto [a,b]=v<src.points.size()?Edge{v,v}:result.edges.at(v-src.points.size());
                for(int k=0;k<2;++k)next.uv[j][k]=(old.uv[slot(a)][k]+old.uv[slot(b)][k])*.5f;
            }
            append(out,next);
        }
        if(!colors.empty()) {
            extend(out,colors);
            for(auto [a,b]:result.edges)for(unsigned k=0;k<3;++k)
                out.push_back(static_cast<unsigned char>((colors[a*3+k]+colors[b*3+k]+1)/2));
        }
        if(!attributes.empty())for(auto i:result.parent)extend(out,slice(attributes,4ull*i,4));
        report.push_back({std::move(src),std::move(result),"XBF"});
    }
    void node(unsigned depth) {
        check(depth<96);
        size_t start=pos,header=out.size();
        size_t nv=number();
        auto flags=number();
        size_t nf=number(),children=number();
        check(nv<=65535 && nf<=100000 && children<=65535 && flags<16);
        take(128);
        auto name=take(number());
        const std::string_view label(reinterpret_cast<const char*>(name.data()),name.size());
        const bool helper=label.starts_with("SLCT") || label.starts_with("#") || label.starts_with("!#") ||
            label.starts_with(">>") || label.starts_with("::") || label.starts_with("~~") ||
            (label.starts_with("?") && !(flags&4));
        extend(out,slice(data,start,pos-start));
        for(size_t i=0;i<children;++i)node(depth+1);
        auto vertices=take(nv*24),faces=take(nf*44);
        auto colors=take(flags&1?nv*3:0),attrs=take(flags&2?nf*4:0);
        start=pos;
        if(flags&4)vertexAnimation();
        const auto motion=slice(data,start,pos-start);
        bool animated=!motion.empty() && qualityLevel==4 && read<int>(motion,4)<0 &&
            -int64_t(read<int>(motion,4))==int64_t(nv)*read<unsigned>(motion,8);
        if(!helper && nv && nf && (motion.empty() || animated)) {
            writeMesh(vertices,faces,colors,attrs,header);
            if(animated)writeMotion(out,motion,report.back());
        } else for(auto block:{vertices,faces,colors,attrs,motion})extend(out,block);
        start=pos;
        if(flags&8)objectAnimation();
        extend(out,slice(data,start,pos-start));
    }
};
}
static Bytes passXbf(View data,Report& report,size_t& remaining) {
    Reader r{data,report,{},0,remaining};
    check(r.number()==1);
    r.take(r.number());
    r.take(r.number());
    extend(r.out,data.first(r.pos));
    while(read<unsigned>(data,r.pos)!=UINT32_MAX)r.node(0);
    check(r.pos+4==data.size());
    extend(r.out,data.last(4));
    remaining=r.remaining;
    return std::move(r.out);
}

Bytes xbf(View data,Report& report) {
    size_t remaining=qualityLevel==4?4096:65535;
    auto first=passXbf(data,report,remaining);
    if(qualityLevel!=4 || !remaining || report.empty())return first;
    // Повторное чтение переносит атрибуты через обе ступени с теми же проверками.
    Report second;
    auto result=passXbf(first,second,remaining);
    check(second.size()==report.size());
    for(size_t i=0;i<report.size();++i) {
        second[i].after.moved+=report[i].after.moved;
        report[i].after=std::move(second[i].after);
    }
    return result;
}
}
