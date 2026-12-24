/**
 * Анализ материалов и блочное движение на пирамиде исходного кадра.
 * Нейросеть обучена на относительном рельефе, не выдаёт метрическую глубину.
 * Первая цель содержит свет, форму и два отклика материалов, вторая — движение, третья — цветовую поправку сцены.
 */
R"NN(
Texture2D current : register(t0);
Texture2D prior : register(t1);
SamplerState smoothSampler : register(s1);
cbuffer Settings { float4 scale; float4 amount; float4 finishing; float4 options; }
float3 color(float2 p) { return current.SampleLevel(smoothSampler,p,2).rgb; }
float y(float3 c) {return dot(c,float3(.299,.587,.114));}
float4 ring(float2 p,float2 r) {
    return float4(y(color(p+float2(r.x,0))),y(color(p-float2(r.x,0))),
                  y(color(p+float2(0,r.y))),y(color(p-float2(0,r.y))));
}
float4 patch(float2 p,float lod,bool old) {
    float2 delta=scale.xy*exp2(lod);
    float2 a=delta*float2(.5,.5),b=delta*float2(.5,-.5);
    if(old)return float4(y(prior.SampleLevel(smoothSampler,p+a,lod).rgb),
        y(prior.SampleLevel(smoothSampler,p-a,lod).rgb),y(prior.SampleLevel(smoothSampler,p+b,lod).rgb),
        y(prior.SampleLevel(smoothSampler,p-b,lod).rgb));
    return float4(y(current.SampleLevel(smoothSampler,p+a,lod).rgb),
        y(current.SampleLevel(smoothSampler,p-a,lod).rgb),y(current.SampleLevel(smoothSampler,p+b,lod).rgb),
        y(current.SampleLevel(smoothSampler,p-b,lod).rgb));
}
float3 motion(float2 uv,float3 center) {
    float2 shift=0;
    float quality=0;
    // Крупный поиск до 16 пикселей, затем уточнение на более мелких уровнях.
    [loop] for(int level=4;level>=0;--level) {
        float4 ref=patch(uv,level,false);
        float2 best=shift;
        float error=1,other=1;
        [loop] for(uint i=0;i<9;++i) {
            float2 offset=(float2(i%3u,i/3u)-1.0)*exp2(float(level));
            float2 trial=shift+offset;
            float4 diff=patch(uv+trial*scale.xy,level,true)-ref;
            float cost=dot(diff,diff)*.25+dot(trial,trial)*.0000002;
            if(cost<error){other=error;error=cost;best=trial;}
            else other=min(other,cost);
        }
        quality=smoothstep(.00001,.00045,other-error)*(1-smoothstep(.0001,.002,error));
        shift=best;
    }
    float2 pos=uv+shift*scale.xy;
    float3 delta=abs(prior.SampleLevel(smoothSampler,pos,2).rgb-center);
    quality*=1-smoothstep(.012,.065,max(delta.r,max(delta.g,delta.b)));
    if(any(pos<0)||any(pos>1))quality=0;
    return float3(shift,quality);
}
// Контекст от четырёх до 128 пикселей нужен для плавной градации целого
// помещения и разделения планов на улице. Не переносим направление камеры.
float4 sceneResponse(float3 center,float2 uv,float4 nearY) {
    float3 m=current.SampleLevel(smoothSampler,uv,4).rgb;
    float3 w=current.SampleLevel(smoothSampler,uv,6).rgb;
    float3 a=current.SampleLevel(smoothSampler,uv,7).rgb;
    float4 f0=float4(center,m.r),f1=float4(m.gb,w.rg),f2=float4(w.b,a);
    float4 f3=nearY-y(center);
    float4 f4=ring(uv,12*scale.xy)-y(center);
    float4 f5=ring(uv,32*scale.xy)-y(center);
)NN"
#include "scene_weights.inc"
R"NN(
    // Впадина темнее с обеих сторон. Односторонняя ступень яркости
    // обычно принадлежит силуэту, её не превращаем в чёрный ореол.
    float2 closePair=min(f3.xz,f3.yw);
    float2 broadPair=min(f4.xz,f4.yw);
    float2 valley=min(closePair*1.6,broadPair);
    float cavity=smoothstep(.011,.115,max(valley.x,valley.y));
    float continuity=1.-smoothstep(.12,.38,abs(y(center)-y(m)));
    float support=smoothstep(.004,.07,max(max(broadPair.x,broadPair.y),y(w)-y(m)));
    // На четверти разрешения сравниваем уклон поверхности и направление
    // перепада освещения. Изменяем только яркость, сохраняя оттенок лампы.
    // Оцениваем свет на сглаженной пирамиде. Выборка высоких частот
    // на большом расстоянии заставляет тени мигать при движении камеры.
    float2 slope=f3.xz-f3.yw;
    float2 radius=scale.xy*32.;
    float2 light=float2(
        y(current.SampleLevel(smoothSampler,uv+float2(radius.x,0),4.5).rgb)-
        y(current.SampleLevel(smoothSampler,uv-float2(radius.x,0),4.5).rgb),
        y(current.SampleLevel(smoothSampler,uv+float2(0,radius.y),4.5).rgb)-
        y(current.SampleLevel(smoothSampler,uv-float2(0,radius.y),4.5).rgb));
    float agreement=dot(light,slope)/max(.10,length(slope));
    float visible=1.-smoothstep(.08,.25,length(slope)+abs(y(center)-y(m)));
    float reflected=visible*clamp(agreement,-.24,.24)*.42;
    o0.rgb+=reflected*saturate(min(min(o0.r,o0.g),o0.b)*3.);
    o0.w=lerp(o0.w*(.58+.42*support),1.,.62*cavity*continuity);
    return saturate(o0);
}
// Широкие бороздки и выпуклости видны на расстоянии нескольких
// текселей карты материалов. Освещение берём с той же поверхности.
float broadPattern(float2 uv,float center) {
    float2 r=scale.xy*10.;
    #define BAND(x,z) y(current.SampleLevel(smoothSampler,uv+r*float2(x,z),2.6).rgb)
    float4 u=float4(BAND(-1,-1),BAND(0,-1),BAND(1,-1),BAND(-1,0))-center;
    float4 v=float4(BAND(1,0),BAND(-1,1),BAND(0,1),BAND(1,1))-center;
    #undef BAND
    float radius=sqrt((dot(u,u)+dot(v,v))*.125);
    float weight=smoothstep(.005,.034,radius)*(1.-smoothstep(.09,.23,radius));
    float inv=1./max(.005,radius);
    u*=inv; v*=inv;
    float4 scores,total=0;
    float weighted=0;
)NN"
#include "pattern_weights.inc"
R"NN(
    float curve=weighted/max(.02,dot(total,float4(1,1,1,1)));
    return clamp(curve*weight*min(.10,radius+.037)*5.,-.052,.052);
}
)NN"
#include "irradiance.inc"
#include "screen_transport.inc"
R"NN(
struct Result { float4 surface:SV_Target0;float4 flow:SV_Target1;float4 scene:SV_Target2;float4 energy:SV_Target3; float4 normalRM:SV_Target4; float4 lightField:SV_Target5; };
Result main(float4 pos:SV_Position) {
    float2 uv=pos.xy/ceil(round(1./scale.xy)*.25);
    float3 center=color(uv);
    float mean=y(center);
    float4 nearY=ring(uv,4*scale.xy),farY=ring(uv,16*scale.xy);
    float4 f0=float4(center,(nearY.x-mean)*3);
    float4 f1=(float4(nearY.yzw,farY.x)-mean)*3;
    float4 f2=float4((farY.yzw-mean)*3,dot(farY,float4(.25,.25,.25,.25)));
)NN"
#include "neural_weights.inc"
R"NN(
    o0=saturate(o0);o1=saturate(o1);
    Result result;
    float roughness=clamp(.74+.19*o1.x+.12*o0.z-.49*o1.z-.16*o0.w,.24,.96);
    result.normalRM=float4(.5,.5,1.,0.);
    result.lightField=float4(.5,.5,0.,0.);
    [branch] if(options.w>0.)result.energy=screenTransport(uv,mean,nearY,farY,o0.y,o1.z,roughness,result.normalRM,result.lightField);
    else result.energy=irradiance(uv,y(current.SampleLevel(smoothSampler,uv,4).rgb));
    result.scene=sceneResponse(center,uv,nearY);
    float skin=o0.z,hair=o0.w,cloth=o1.x,leaf=o1.y,metal=o1.z;
    // Мягкое рассеяние на коже и узкие блики волокон. Материалы
    // смешиваются непрерывно при изменении освещения или масштаба.
    float gloss=.21*skin+.25*hair+.1*cloth+.24*leaf+.72*metal;
    o0.x=lerp(o0.x,.5,.19*skin);
    o0.x+=clamp(mean-f2.w,-.09,.09)*(.27*hair+.16*cloth);
    float grain=.33+.26*hair+.2*cloth+.21*leaf-.25*skin;
    // В режиме реконструкции второй канал нужен для защиты кожи.
    // В режиме одного освещения neuralFinish читает из него рельеф.
    bool reconstruct=amount.w>0. || finishing.x>0.;
    result.surface=float4(o0.x,reconstruct?skin:o0.y,gloss,grain);
    float3 track=0;
    if(options.x==2)track=motion(uv,center);
    float pattern=o1.w;
    if(reconstruct)
        pattern=.5+broadPattern(uv,y(current.SampleLevel(smoothSampler,uv,2.6).rgb));
    result.flow=float4((track.xy+32)/64,track.z,pattern);
    return result;
}
)NN"
