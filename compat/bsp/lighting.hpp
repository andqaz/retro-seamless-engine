/**
 * Общая модель прямого света для карт Quake. Извлекает лампы из сущностей,
 * вычисляет видимость в мировом пространстве и модулирует каждый слой отдельно.
 * Исходная карта задаёт отражённый свет и предел коррекции в тёмных местах.
 */
#pragma once
#include "bounce.hpp"
#include <charconv>
#include <string_view>

namespace rse::bsp {

inline float number(std::string_view& s,float fallback){
    while(!s.empty() && s.front()==' ')s.remove_prefix(1);
    if(s.empty())return fallback;
    float f=0;
    auto end=s.data()+s.size();
    auto result=std::from_chars(s.data(),end,f);
    if(result.ec!=std::errc{} || !std::isfinite(f))return fallback;
    s.remove_prefix(size_t(result.ptr-s.data()));
    return f;
}
inline Vec triple(std::string_view s){
    return {number(s,0),number(s,0),number(s,0)};
}
inline std::string_view quoted(std::string_view& s){
    auto i=s.find('"');
    if(i==s.npos)return {};
    auto end=s.find('"',i+1);
    if(end==s.npos)return {};
    auto value=s.substr(i+1,end-i-1);
    s.remove_prefix(end+1);
    return value;
}
/// Читает только точечные источники. Пропущенный цвет для обычной лампы нейтрален.
inline std::vector<Lamp> sources(const World& world){
    auto data=world.lump(0);
    std::string_view text(reinterpret_cast<const char*>(data.data()),data.size());
    std::vector<Lamp> lamps;
    while(!text.empty()){
        auto end=text.find('}');
        if(end==text.npos)break;
        auto block=text.substr(0,end);
        text.remove_prefix(end+1);
        std::string_view type,position,color;
        float power=300;
        unsigned style=0;
        for(;;){
            auto key=quoted(block);
            if(key.empty())break;
            auto value=quoted(block);
            if(key=="classname")type=value;
            if(key=="origin")position=value;
            if(key=="light" || key=="_light")power=number(value,power);
            if(key=="_color")color=value;
            if(key=="style")style=unsigned(std::clamp(number(value,0),0.f,255.f));
        }
        if(!type.starts_with("light") || position.empty() || power<=0)continue;
        Vec p=triple(position),rgb=triple(color);
        if(!valid(p)||!valid(rgb))continue;
        bool flame=type.find("torch")!=type.npos || type.find("flame")!=type.npos;
        if(color.empty())rgb=flame?Vec{1,.53f,.21f}:type.find("fluoro")!=type.npos?Vec{.58f,.80f,1}:world.version==29?Vec{.72f,.86f,1}:Vec{.87f,.94f,1};
        float peak=std::max({rgb.x,rgb.y,rgb.z});
        if(peak<=0)continue;
        float radius=world.version==46?std::sqrt(power)*59.f:power*(world.version==38?1.65f:1.25f);
        lamps.push_back({p,rgb*(1.f/peak),std::clamp(radius,80.f,768.f),style,{},1.f,flame});
        check(lamps.size()<=4096);
    }
    return lamps;
}
/// Возвращает число изменённых отсчётов. Формат RGB совпадает с порядком байтов QLIT/IBSP.
inline size_t illuminate(const World& world,const std::vector<Lamp>& primary,Bytes& rgb){
    auto provision=scattered(world,primary);
    const auto& lamps=provision.size()*world.patches.size()<140000000?provision:primary;
    check(rgb.size()==world.samples*3);
    std::vector<unsigned char> visited(world.samples);
    std::vector<const Lamp*> nearby;
    size_t changed=0;
    size_t remaining=180000000;
    check(world.patches.size()*lamps.size()<=remaining);
    for(auto& patch:world.patches){
        Vec center=patch.origin+patch.u*(.5f*(patch.w-1))+patch.v*(.5f*(patch.h-1));
        float extent=.5f*(std::sqrt(dot(patch.u,patch.u))*patch.w+std::sqrt(dot(patch.v,patch.v))*patch.h);
        nearby.clear();
        for(auto& lamp:lamps){
            if(lamp.style!=patch.style)continue;
            Vec delta=lamp.p-center;
            float limit=lamp.radius+extent;
            if(dot(delta,patch.normal)>0 && dot(delta,delta)<limit*limit)nearby.push_back(&lamp);
        }
        if(nearby.empty() && patch.style!=0)continue;
        size_t cost=nearby.size()*patch.w*patch.h;
        check(cost<=remaining);
        remaining-=cost;
        for(unsigned j=0;j<patch.h;++j)for(unsigned i=0;i<patch.w;++i){
            size_t offset=patch.offset+j*patch.stride+i;
            if(visited[offset])continue;
            visited[offset]=1;
            auto c=rgb.data()+offset*3;
            float level=(c[0]+2.f*c[1]+c[2])*.25f;
            if(level<3)continue;
            Vec pos=patch.origin+patch.u*float(i)+patch.v*float(j)+patch.normal*1.5f;
            Vec energy{};
            float possible=0,received=0;
            Vec diffuse{};
            for(auto lamp:nearby){
                Vec delta=lamp->p-pos;
                float d2=dot(delta,delta),r2=lamp->radius*lamp->radius;
                if(d2>=r2)continue;
                float cosine=std::clamp(dot(delta,patch.normal)/std::sqrt(16+d2),0.f,1.f);
                float fade=1-d2/r2;
                float e=cosine*fade*fade/(1+4*d2/r2);
                if(e<.008f)continue;
                if(lamp->power<1){
                    float facing=std::clamp(-dot(lamp->axis,delta)/std::sqrt(16+d2),0.f,1.f);
                    if(facing>.01f && world.visible(pos,lamp->p))
                        diffuse=diffuse+lamp->color*(lamp->power*e*facing);
                    continue;
                }
                possible+=e;
                if(!world.visible(pos,lamp->p))continue;
                energy=energy+lamp->color*e;
                received+=e;
            }
            // Полусфера непрямого света. Небольшая дальность сохраняет
            // локальные контактные тени даже в комнатах без точечных ламп.
            float open=0,weight=0;
            if(patch.style==0){
                constexpr Vec rays[]={{0,0,1},{0,0,-1},{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},
                    {.58f,.58f,.58f},{-.58f,.58f,.58f},{.58f,-.58f,.58f},{-.58f,-.58f,.58f}};
                for(auto d:rays){
                    float w=dot(d,patch.normal);
                    if(w<=.01f)continue;
                    weight+=w;
                    if(world.visible(pos,pos+d*96.f))open+=w;
                }
            }
            if(possible==0 && weight==0)continue;
            float exposure=weight>0?open/weight:0;
            float ambient=weight>0?(exposure-.68f)*.69f:0;
            float strength=received/(.24f+received);
            float obscured=(possible-received)/(.32f+possible);
            float base=1-.24f*obscured-.07f*possible/(.4f+possible);
            Vec hue=energy*(1/(received+.0001f));
            float average=dot(hue,{.299f,.587f,.114f});
            float channels[]={hue.x,hue.y,hue.z};
            float bounce[]={diffuse.x,diffuse.y,diffuse.z};
            float shelf=std::min(1.f,level/20.f);
            float response=world.version==46?.64f:1.f;
            bool different=false;
            for(int k=0;k<3;++k){
                const float sky[]={.68f,.90f,1.20f};
                float gain=base+strength*(.76f+1.12f*(channels[k]-average));
                gain+=ambient*(ambient>0?sky[k]:1.f);
                float indirect=response*54.f*bounce[k]/(.19f+.55f*diffuse.y+.45f*bounce[k]);
                // Широкий ореол на видимой стороне стены сохраняет цвет лампы.
                float spread=received/(.055f+received);
                float direct=(24.f*strength+19.f*spread)*channels[k]*response;
                float fill=exposure*sky[k]*(world.version==29?6.f:8.f);
                float delta=(gain-1)*c[k]+shelf*(direct+fill+indirect);
                if(delta>0)delta*=float(255-c[k])/(255-c[k]+delta);
                auto value=static_cast<unsigned char>(std::clamp(c[k]+delta+.5f,0.f,255.f));
                different|=value!=c[k];
                c[k]=value;
            }
            changed+=different;
        }
    }
    return changed;
}
}
