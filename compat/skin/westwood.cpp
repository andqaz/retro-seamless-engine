/**
 * Пересобирает треугольные W3D внутри BIG, MIX и отдельных файлов.
 * Общая сетка smooth определяет происхождение вершин и граней. Потоки
 * материалов каждого прохода разворачиваются с той же индексацией.
 * Меши с деревьями коллизий или неизвестными каналами остаются исходными.
 */
#include "catalog.hpp"

namespace rse::skin {
namespace {
struct Chunk {
    unsigned id;
    View bytes;
    bool container;
};

std::vector<Chunk> chunks(View data) {
    std::vector<Chunk> result;
    while(!data.empty()) {
        unsigned id=read<unsigned>(data,0),flags=read<unsigned>(data,4);
        auto body=slice(data,8,flags&0x7fffffffu);
        check(result.size()<4096);
        result.push_back({id,body,bool(flags>>31)});
        data=data.subspan(8+body.size());
    }
    return result;
}

void write(Bytes& out,Chunk c,View body) {
    check(body.size()<=0x7fffffffu);
    append(out,c.id);
    append(out,unsigned(body.size())|(c.container?0x80000000u:0u));
    extend(out,body);
}

struct Channels {
    const Surface& original;
    const Result& result;

    Bytes vertex(Chunk c) const {
        Bytes out(c.bytes.begin(),c.bytes.end());
        size_t stride=c.id==3?12:c.id==14||c.id==0x4a?8:4;
        if(c.id==0x39 && out.size()==4)return out;
        check(out.size()==stride*original.points.size());
        for(auto [a,b]:result.edges) {
            size_t i=a*stride,j=b*stride;
            if(c.id==3) {
                auto n=unit(read<Vec>(c.bytes,i)+read<Vec>(c.bytes,j));
                check(length(n)>.9f);
                append(out,n);
            } else if(c.id==0x4a) {
                for(size_t k:{0u,4u}) {
                    float uv=.5f*(read<float>(c.bytes,i+k)+read<float>(c.bytes,j+k));
                    check(std::isfinite(uv));
                    append(out,uv);
                }
            } else if(c.id==0x22) {
                // Исходные индексы сглаживания не должны склеивать разные швы.
                append(out,unsigned(out.size()/4));
            } else if(c.id==0x39 || c.id==14) {
                check(!std::memcmp(c.bytes.data()+i,c.bytes.data()+j,stride));
                extend(out,slice(c.bytes,i,stride));
            } else {
                for(size_t k=0;k<4;++k)out.push_back(uint8_t((c.bytes[i+k]+c.bytes[j+k]+1)/2));
            }
        }
        return out;
    }

    Bytes faces(Chunk c) const {
        if(c.id!=0x20 && c.bytes.size()==4)return Bytes(c.bytes.begin(),c.bytes.end());
        const size_t stride=c.id==0x20?32:4;
        check(c.bytes.size()==stride*original.faces.size());
        Bytes out;
        const auto& mesh=result.mesh;
        for(size_t i=0;i<mesh.faces.size();++i) {
            auto src=slice(c.bytes,stride*result.parent.at(i),stride);
            if(c.id!=0x20) {extend(out,src);continue;}
            auto f=mesh.faces[i];
            auto a=mesh.points[f[0]],b=mesh.points[f[1]],d=mesh.points[f[2]];
            auto n=unit(cross(b-a,d-a));
            if(length(n)<.9f)n=read<Vec>(src,16);
            if(dot(n,read<Vec>(src,16))<0)n=n*(-1.f);
            append(out,f);
            append(out,read<unsigned>(src,12));
            append(out,n);
            append(out,dot(n,a));
        }
        return out;
    }

    Bytes pass(View data,bool texture=false) const {
        Bytes out;
        for(auto c:chunks(data)) {
            if(!texture && c.id==0x48 && c.container)write(out,c,pass(c.bytes,true));
            else if(c.id==(texture?0x49u:0x3au))write(out,c,faces(c));
            else if(texture?c.id==0x4a:(c.id==0x39 || c.id==0x3b))write(out,c,vertex(c));
            else check(false);
        }
        return out;
    }
};

Bytes rebuild(View body,Report& report,size_t offset) {
    const auto parts=chunks(body);
    std::map<unsigned,View> streams;
    for(auto c:parts) {
        if(c.id==0x38)continue;
        check(streams.emplace(c.id,c.bytes).second);
    }
    auto header=streams.at(31),positions=streams.at(2),triangles=streams.at(32);
    check(header.size()==116 && read<unsigned>(header,0)==0x40002);
    const auto nf=read<unsigned>(header,40),nv=read<unsigned>(header,44);
    check(nv && nv<=65535 && nf && nf<=65535 && positions.size()==12ull*nv &&
          triangles.size()==32ull*nf && streams.at(3).size()==positions.size());
    // Не меняем коллизионные прокси и скрытые ограничивающие объёмы.
    check((read<unsigned>(header,4)&0xff0u)==0 && !streams.contains(0x90));
    Surface s;
    for(unsigned i=0;i<nv;++i) {
        s.points.push_back(read<Vec>(positions,12*i));
        s.weights.push_back(streams.contains(14)?read<uint64_t>(streams.at(14),8*i):0);
    }
    for(unsigned i=0;i<nf;++i)s.faces.push_back(read<Tri>(triangles,32*i));
    unsigned budget=qualityLevel==4?nf*3/2:nf/5;
    auto result=smooth(s,std::min({budget,65535-nv,(65535-nf)/2}));
    if(!result.moved)return {};
    const auto& mesh=result.mesh;
    check(result.parent.size()==mesh.faces.size() && mesh.points.size()==nv+result.edges.size());
    Channels channels{s,result};
    Bytes out;
    for(auto c:parts) {
        switch(c.id) {
        case 31: {
            Bytes meta(header.begin(),header.end());
            field(meta,40,mesh.faces.size());
            field(meta,44,mesh.points.size());
            Vec low=read<Vec>(header,76),high=read<Vec>(header,88),center=read<Vec>(header,100);
            float radius=read<float>(header,112);
            for(auto v:mesh.points) {
                low={std::min(low.x,v.x),std::min(low.y,v.y),std::min(low.z,v.z)};
                high={std::max(high.x,v.x),std::max(high.y,v.y),std::max(high.z,v.z)};
                radius=std::max(radius,length(v-center));
            }
            put(meta,76,low);put(meta,88,high);put(meta,112,radius);
            write(out,c,meta);
            break;
        }
        case 2: {
            Bytes buf;
            for(auto v:mesh.points)append(buf,v);
            write(out,c,buf);
            break;
        }
        case 3: case 14: case 0x22:write(out,c,channels.vertex(c));break;
        case 32:write(out,c,channels.faces(c));break;
        case 0x38:write(out,c,channels.pass(c.bytes));break;
        case 0x28:case 0x29:case 0x2a:case 0x30:write(out,c,c.bytes);break;
        default:check(false);
        }
    }
    report.push_back({std::move(s),std::move(result),std::to_string(offset)});
    return out;
}
}

Bytes westwood(View data,Report& report) {
    Bytes out;
    for(auto c:chunks(data)) {
        Bytes mesh;
        if(!c.id && c.container) {
            try {mesh=rebuild(c.bytes,report,size_t(c.bytes.data()-data.data()));}
            catch(const std::invalid_argument&) {write(out,c,c.bytes);continue;}
            catch(const std::out_of_range&) {write(out,c,c.bytes);continue;}
        }
        write(out,c,mesh.empty()?c.bytes:View(mesh));
    }
    return out;
}
}


