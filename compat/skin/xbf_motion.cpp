/**
 * Переносит разбиение XBF на ключевые позы с неизменным порядком кадров.
 * Координаты хранятся в локальном фиксированном масштабе, индекс освещения
 * переносится от ближайшего по нормали конца ребра без интерполяции кодов.
 */
#include "skin.hpp"

namespace rse::skin {
namespace {
struct Sample {int16_t x,y,z; uint16_t light;};
static_assert(sizeof(Sample)==8);
Vec point(Sample v){return {float(v.x),float(v.y),float(v.z)};}
int16_t quantize(float x){return int16_t(std::clamp(std::round(x),-32768.f,32767.f));}
Vec area(const Tri& f,const std::vector<Vec>& v) {
    return cross(v[f[1]]-v[f[0]],v[f[2]]-v[f[0]]);
}
void pose(Bytes& out,View frame,const Record& rec) {
    auto& src=rec.before;
    auto& dst=rec.after;
    std::vector<Vec> points,normals(src.points.size());
    points.reserve(dst.mesh.points.size());
    for(size_t j=0;j<src.points.size();++j)points.push_back(point(read<Sample>(frame,8*j)));
    for(auto f:src.faces) {
        auto normal=unit(area(f,points));
        for(auto v:f)normals[v]=normals[v]+normal;
    }
    for(auto& n:normals)n=unit(n);
    std::vector<Sample> extra;
    for(auto [a,b]:dst.edges){
        Vec edge=points[b]-points[a],mid=(points[b]+points[a])*.5f;
        float x=dot(edge,normals[a]),y=dot(edge,normals[b]);
        Vec pos=mid;
        if(dot(normals[a],normals[b])>.3f && x*y<0) {
            float limit=length(edge)*.10f;
            pos=pos+unit(normals[a]+normals[b])*std::clamp((y-x)*.125f,-limit,limit);
        }
        auto code=read<Sample>(frame,8ull*(std::abs(x)<std::abs(y)?a:b)).light;
        extra.push_back({quantize(pos.x),quantize(pos.y),quantize(pos.z),code});
        points.push_back(point(extra.back()));
    }
    // При сильном изгибе сустава возвращаем всю позу к линейным серединам.
    // Каждая общая вершина при этом остаётся общей по обе стороны шва.
    for(size_t i=0;i<dst.parent.size();++i) {
        auto before=area(src.faces[dst.parent[i]],points);
        auto after=area(dst.mesh.faces[i],points);
        if(dot(before,after)>=.04f*dot(before,before))continue;
        for(size_t j=0;j<extra.size();++j){
            auto [a,b]=dst.edges[j];
            auto p=(points[a]+points[b])*.5f;
            extra[j]={quantize(p.x),quantize(p.y),quantize(p.z),extra[j].light};
        }
        break;
    }
    extend(out,frame);
    for(auto sample:extra)append(out,sample);
}
}

void writeMotion(Bytes& out,View motion,const Record& rec) {
    const size_t oldCount=rec.before.points.size(),newCount=rec.after.mesh.points.size();
    if(oldCount==newCount){extend(out,motion);return;}
    size_t frames=read<unsigned>(motion,0),used=read<unsigned>(motion,8);
    size_t head=20+4*used;
    check(used && used*newCount<=(12u<<20)/8 && read<unsigned>(motion,head-4)==oldCount*used);
    size_t start=out.size();
    extend(out,motion.first(head));
    put(out,start+4,-int(used*newCount));
    field(out,start+head-4,used*newCount);
    for(size_t i=0;i<used;++i)pose(out,slice(motion,head+i*oldCount*8,oldCount*8),rec);
    if(read<uint16_t>(motion,head-6))for(size_t i=0;i<frames;++i) {
        auto offset=read<unsigned>(motion,head+used*oldCount*8+i*4);
        if(offset) {
            check((offset-1)%(4*oldCount)==0 && (offset-1)/(4*oldCount)<used);
            offset=unsigned(1+(offset-1)/(4*oldCount)*(4*newCount));
        }
        append(out,offset);
    }
}
}
