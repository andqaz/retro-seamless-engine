/**
 * Оценка фактуры окружения в окне 17×17. По согласованности перепадов
 * выделяет окрашенные панели, канавки, зернистый камень и гладкие зоны.
 * Коррекция выполняется при заполнении GPU-кеша до генерации mip-уровней.
 */
#include "material_classifier.inc"
R"CTX(
#ifdef RSE_WORLD_NET
// Веса падают на швах, границах прозрачности и сильных скачках яркости.
vec3 contextSurface(vec2 uv,vec2 sz,vec3 baseColor,vec3 result,
                    float edge,float ridge,float noise,float detail){
    float y=lum(baseColor);
    vec2 sum=vec2(0.0),mass=vec2(0.0);
    vec3 mean=4.0*baseColor;
    vec4 a,b;
    float grad=0.0,variation=0.0;
    for(int i=0;i<4;++i){
        vec2 dir=vec2(i==0?1.0:i==1?-1.0:0.0,i==2?1.0:i==3?-1.0:0.0)/sz;
        vec4 nearTap=textureLod(sourceMap,uv+dir*3.0,0.0);
        vec4 farTap=textureLod(sourceMap,uv+dir*8.0,0.0);
        vec2 delta=vec2(y-lum(nearTap.rgb),y-lum(farTap.rgb));
        mean+=nearTap.rgb+farTap.rgb;
        a[i]=delta.x;
        b[i]=delta.y;
        vec2 w=(1.0-smoothstep(vec2(.06),vec2(.21),abs(delta)))*step(vec2(.995),vec2(nearTap.a,farTap.a));
        sum+=delta*w;
        mass+=w;
        grad+=delta.x*delta.y;
        variation+=abs(delta.x*delta.y);
    }
    vec2 band=sum/max(mass,vec2(1.0));
    float stable=smoothstep(.15,.85,grad/(variation+.0004));
    float neutral=1.0-smoothstep(.08,.34,max(max(baseColor.r,baseColor.g),baseColor.b)-min(min(baseColor.r,baseColor.g),baseColor.b));
    mean/=12.0;
    vec4 material=classifyContext(
        vec4(mean.r-mean.g,mean.g-mean.b,dot(mean,vec3(1.0/3.0)),dot(abs(a),vec4(.25))),
        vec4(dot(abs(b),vec4(.25)),dot(abs(a-b),vec4(.25)),
             abs(a.x+a.y-a.z-a.w),abs(b.x+b.y-b.z-b.w)));
    // Металл, минералы, дерево и электроника. Смешиваем реакции непрерывно,
    // чтобы не появлялось швов между соседними предсказаниями.
    float panel=stable*neutral;
    float groove=ridge*stable;
    float stone=(1.0-ridge)*neutral*(1.0-noise);
    float guard=(1.0-smoothstep(.032,.084,variation))*
                (1.0-smoothstep(.036,.087,edge))*smoothstep(.003,.016,edge);
    float relief=band.x*(.27*stone+.46*panel+.35*groove)+band.y*.18*panel;
    vec4 response=vec4(.46*band.x+.54*detail,.25*band.y+.14*band.x,
                       .29*band.x+.44*detail*ridge,.16*detail);
    relief+=dot(response,material)*stable;
    // Однородная краска не должна превращаться в крупное зерно.
    // Поддерживаем контур, если он продолжается вдоль одной из осей.
    vec2 across=abs(vec2(a.x-a.y,a.z-a.w));
    vec2 farAcross=abs(vec2(b.x-b.y,b.z-b.w));
    float support=max(min(across.x,farAcross.x),min(across.y,farAcross.y));
    float directed=smoothstep(.016,.075,support);
    float trust=.22+.43*ridge+.35*directed;
    float correction=clamp(relief*trust+detail*(.28*groove-.56*noise*(1.0-directed)),-.045,.045);
    // Формируем профиль кромки только у вытянутых пазов, без глобальной резкости.
    float bevel=dot(a,vec4(-1,1,-1,1));
    correction+=clamp(bevel,-.10,.10)*.19*directed*ridge*(1.0-material.w);
    return result+guard*correction*clamp(result/max(.12,y),.65,1.28);
}
#endif
)CTX"

