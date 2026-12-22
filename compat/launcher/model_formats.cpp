/**
 * Адаптеры MD2 и MD3. Пересобирают смещения и команды отрисовки после
 * общего разбиения. Исходные координаты и теги всех поз сохраняются.
 */
#include "model_data.hpp"
#include <algorithm>
#include <cmath>
#include <cctype>
#include <map>
#include <string>

namespace rse::mesh {
namespace {
bool masked(View bytes) {
    std::string name;
    for(auto c:bytes) {
        if(!c) break;
        name+=static_cast<char>(std::tolower(c));
    }
    for(auto word:{"alpha","glass","transparent","flare","glow","sprite","smoke","foliage"})
        if(name.find(word)!=std::string::npos) return true;
    return false;
}
float finite(float x) { check(std::isfinite(x) && std::abs(x)<1e7f); return x; }
constexpr float angle=6.28318530718f/255.f;

Bytes surface(View data,unsigned frames,bool portrait) {
    auto get=[data](size_t pos){return read<unsigned>(data,pos);};
    check(get(0)==0x33504449 && get(72)==frames && get(104)==data.size());
    auto shaders=get(76),nv=get(80),nf=get(84);
    size_t tri=get(88),mat=get(92),uv=get(96),xyz=get(100);
    check(nv && nv<1000 && nf && nf<2000 && shaders<=256 && std::min({tri,mat,uv,xyz})>=108);
    if(masked(slice(data,4,64))) return {};
    for(unsigned i=0;i<shaders;++i) if(masked(slice(data,mat+i*68,64))) return {};
    Model model;
    model.faces.resize(nf);
    for(unsigned i=0;i<nf;++i) for(unsigned j=0;j<3;++j) {
        auto v=get(tri+i*12+j*4);
        check(v<nv);
        model.faces[i][j]={v,v};
    }
    for(unsigned i=0;i<nv;++i)
        model.uv.push_back({finite(read<float>(data,uv+8*i)),finite(read<float>(data,uv+8*i+4))});
    for(unsigned f=0;f<frames;++f) {
        auto& pose=model.poses.emplace_back();
        for(unsigned i=0;i<nv;++i) {
            auto pos=xyz+(f*nv+i)*8;
            auto axis=[&](size_t at){ return read<int16_t>(data,pos+at)/64.f; };
            float lat=read<uint8_t>(data,pos+7)*angle,lng=read<uint8_t>(data,pos+6)*angle;
            pose.push_back({{axis(0),axis(2),axis(4)},
                {std::cos(lat)*std::sin(lng),std::sin(lat)*std::sin(lng),std::cos(lng)}});
        }
    }
    if(!tessellate(model,portrait) && !refine(model,std::min({999-nv,(1999-nf)/2,nf/7}))) return {};
    Bytes out;
    extend(out,slice(data,0,108));
    field(out,80,model.uv.size());
    field(out,84,model.faces.size());
    field(out,92,out.size());
    extend(out,slice(data,mat,shaders*68));
    field(out,88,out.size());
    for(auto f:model.faces) for(auto v:f) append(out,v.vertex);
    field(out,96,out.size());
    for(auto st:model.uv) append(out,st);
    field(out,100,out.size());
    for(unsigned f=0;f<frames;++f) {
        std::vector<Vec> decoded;
        for(auto v:model.poses[f]) {
            auto pack=[&](float value) {
                auto code=static_cast<int16_t>(std::clamp(std::lround(value*64),-32768L,32767L));
                append(out,code);
                return code/64.f;
            };
            decoded.push_back({pack(v.point.x),pack(v.point.y),pack(v.point.z)});
            auto lat=(std::lround(std::atan2(v.normal.y,v.normal.x)/angle)+255)%255;
            auto lng=std::lround(std::acos(std::clamp(v.normal.z,-1.f,1.f))/angle);
            append(out,static_cast<uint16_t>(lat*256+lng));
        }
        if(!validPose(model,f,decoded)) return {};
    }
    field(out,104,out.size());
    return out;
}

// Соединяем только соседей с общими UV. В полосе направление обхода
// очередной грани чередуется, иначе движок отсечёт каждую вторую грань.
void appendCommands(Bytes& out,const Model& model,unsigned width,unsigned height) {
    using Edge=std::array<unsigned,4>;
    auto key=[](Corner a,Corner b){ return Edge{a.vertex,a.uv,b.vertex,b.uv}; };
    std::map<Edge,std::vector<std::pair<size_t,Corner>>> edges;
    for(size_t i=0;i<model.faces.size();++i) {
        const auto& face=model.faces[i];
        for(unsigned j=0;j<3;++j)
            edges[key(face[j],face[(j+1)%3])].emplace_back(i,face[(j+2)%3]);
    }
    std::vector<bool> used(model.faces.size());
    for(size_t i=0;i<model.faces.size();++i) {
        if(used[i]) continue;
        used[i]=true;
        const auto& face=model.faces[i];
        std::vector<Corner> strip(face.begin(),face.end());
        for(;;) {
            size_t n=strip.size();
            auto a=strip[n-2],b=strip[n-1];
            auto it=edges.find(n%2?key(b,a):key(a,b));
            if(it==edges.end()) break;
            auto& candidates=it->second;
            while(!candidates.empty() && used[candidates.back().first]) candidates.pop_back();
            if(candidates.empty()) break;
            used[candidates.back().first]=true;
            strip.push_back(candidates.back().second);
        }
        append(out,static_cast<unsigned>(strip.size()));
        for(auto p:strip) {
            auto st=model.uv[p.uv];
            append(out,(st[0]+.5f)/float(width));
            append(out,(st[1]+.5f)/float(height));
            append(out,p.vertex);
        }
    }
    append(out,0);
}

unsigned nearest(Vec normal,std::span<const Vec> table) {
    float best=-2;
    unsigned index=0;
    for(unsigned i=0;i<table.size();++i) {
        auto n=table[i];
        float score=n.x*normal.x+n.y*normal.y+n.z*normal.z;
        if(score>best) { best=score;index=i; }
    }
    return index;
}
}

Bytes convertMD3(View data,bool portrait) {
    auto frames=read<unsigned>(data,76),parts=read<unsigned>(data,84);
    size_t start=read<unsigned>(data,100),end=read<unsigned>(data,104);
    check(read<unsigned>(data,0)==0x33504449 && read<unsigned>(data,4)==15 &&
          frames && frames<=1024 && parts && parts<=32 && start>=108 && start<=end && end<=data.size());
    Bytes out;
    extend(out,slice(data,0,start));
    bool changed=false;
    for(unsigned i=0;i<parts;++i) {
        size_t bytes=read<unsigned>(data,start+104);
        check(bytes>=108 && bytes<=end-start);
        auto original=slice(data,start,bytes);
        auto converted=surface(original,frames,portrait);
        changed|=!converted.empty();
        extend(out,converted.empty()?original:View(converted));
        start+=bytes;
    }
    if(!changed) return {};
    field(out,104,out.size());
    return out;
}

Bytes convertMD2(View data,std::span<const Vec> table) {
    auto get=[data](size_t pos){return read<unsigned>(data,pos);};
    auto w=get(8),h=get(12),stride=get(16),skins=get(20),nv=get(24),nt=get(28),nf=get(32),frames=get(40);
    size_t names=get(44),uv=get(48),tri=get(52),start=get(56),end=get(64);
    check(get(0)==0x32504449 && get(4)==8 && table.size()==162 && w && h && skins<=32 &&
          nv && nv<=2048 && nt && nt<=4096 && nf && nf<=4096 && frames && frames<=512 &&
          stride==40+nv*4 && std::min({names,uv,tri,start})>=68 && start+stride*frames<=end &&
          end<=data.size() && names+skins*64<=end && uv+nt*4<=end && tri+nf*12<=end);
    for(unsigned i=0;i<skins;++i) if(masked(slice(data,names+i*64,64))) return {};
    Model model;
    for(unsigned i=0;i<nt;++i) model.uv.push_back({float(read<int16_t>(data,uv+4*i)),float(read<int16_t>(data,uv+4*i+2))});
    model.faces.resize(nf);
    for(unsigned i=0;i<nf;++i) for(unsigned j=0;j<3;++j) {
        auto at=tri+12*i+2*j;
        model.faces[i][j]={read<uint16_t>(data,at),read<uint16_t>(data,at+6)};
    }
    for(unsigned f=0;f<frames;++f) {
        auto& pose=model.poses.emplace_back();
        auto base=start+stride*f;
        for(unsigned i=0;i<nv;++i) {
            auto point=slice(data,base+40+4*i,4);
            check(point[3]<table.size());
            auto axis=[&](unsigned j){
                return finite(point[j]*finite(read<float>(data,base+4*j))+finite(read<float>(data,base+12+4*j)));
            };
            pose.push_back({{axis(0),axis(1),axis(2)},table[point[3]]});
        }
    }
    if(!refine(model,std::min({2048-nv,4096-nt,(4096-nf)/2,nf/9}))) return {};
    Bytes out;
    extend(out,slice(data,0,68));
    field(out,16,40+model.poses[0].size()*4);
    field(out,24,model.poses[0].size());
    field(out,28,model.uv.size());
    field(out,32,model.faces.size());
    field(out,44,out.size());
    extend(out,slice(data,names,64*skins));
    field(out,48,out.size());
    for(auto& st:model.uv) for(auto& x:st) {
        x=std::round(x);
        append(out,static_cast<int16_t>(x));
    }
    field(out,52,out.size());
    for(auto face:model.faces) {
        for(auto p:face) append(out,static_cast<uint16_t>(p.vertex));
        for(auto p:face) append(out,static_cast<uint16_t>(p.uv));
    }
    field(out,56,out.size());
    for(unsigned f=0;f<frames;++f) {
        auto base=start+stride*f;
        extend(out,slice(data,base,40));
        std::vector<Vec> decoded;
        for(auto v:model.poses[f]) {
            auto pack=[&](float value,unsigned j){
                float scale=read<float>(data,base+4*j),bias=read<float>(data,base+12+4*j);
                auto code=decoded.size()<nv?data[base+40+4*decoded.size()+j]:
                    static_cast<uint8_t>(std::clamp(std::round(scale?(value-bias)/scale:0.f),0.f,255.f));
                append(out,code);
                return code*scale+bias;
            };
            decoded.push_back({pack(v.point.x,0),pack(v.point.y,1),pack(v.point.z,2)});
            append(out,static_cast<uint8_t>(nearest(v.normal,table)));
        }
        if(!validPose(model,f,decoded)) return {};
    }
    field(out,60,out.size());
    size_t commands=out.size();
    appendCommands(out,model,w,h);
    field(out,36,(out.size()-commands)/4);
    field(out,64,out.size());
    return out;
}
}
