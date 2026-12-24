/**
 * Реконструкция повторяемого материала 2× из исходного уровня без мип-смещения.
 * Кубическое ядро ограничено локальным диапазоном, альфа берётся из исходного
 * текселя. Уменьшение контраста на сильных перепадах защищает швы.
 */
R"RSE(
uniform sampler2D sourceMap;
uniform int texturesOnly;
vec4 weights(float t) {
    float u=t*t, v=u*t;
    return vec4(-t+2.0*u-v,2.0-5.0*u+3.0*v,t+4.0*u-3.0*v,-u+v)*0.5;
}
float lum(vec3 c){return dot(c,vec3(.299,.587,.114));}
)RSE"
#include "fabric_cleanup.inc"
#include "character_detail.inc"
#include "material_network.inc"
#include "material_context.inc"
R"RSE(
void main(){
    vec2 sz=vec2(textureSize(sourceMap,0));
#ifdef RSE_WORLD_NET
    // Одна оценка сети даёт все четыре дочерних текселя.
    if(predictOnly!=0){
        vec2 origin=floor(gl_FragCoord.xy);
        vec4 color=texelFetch(sourceMap,ivec2(origin),0);
        gl_FragColor=worldResidual(origin,sz,color);
        return;
    }
#endif
    vec2 pos=gl_FragCoord.xy*.5-.5;
    vec2 base=floor(pos)+.5;
    vec4 wx=weights(fract(pos.x)),wy=weights(fract(pos.y));
    vec4 center=texelFetch(sourceMap,ivec2(gl_FragCoord.xy*.5),0);
    vec3 lo=center.rgb,hi=lo,estimate=vec3(0),ring=vec3(0);
    float mass=0.0;
    vec2 slope=vec2(0);
    float variation=0.0,range2=0.0;
    vec2 axisVariation=vec2(0);
    for(int j=0;j<4;j++)for(int i=0;i<4;i++){
        vec2 delta=vec2(i-1,j-1);
        vec2 at=base+delta;
#ifdef RSE_WORLD_NET
        if(characterMode!=0)at=clamp(at,vec2(.5),sz-.5);
#endif
        vec4 tex=textureLod(sourceMap,at/sz,0.0);
        vec3 c=mix(center.rgb,tex.rgb,1.0-smoothstep(.015,.15,abs(tex.a-center.a)));
        estimate+=c*wx[i]*wy[j];
        if(i>=1&&i<=2&&j>=1&&j<=2){lo=min(lo,c);hi=max(hi,c);}
        float diff=lum(c-center.rgb);
        vec3 gap=c-center.rgb;
        float distance2=dot(gap,gap);
        range2=max(range2,distance2);
        float weight=1.0/(1.0+68.0*distance2);
        // Однонаправленный переход обозначает кромку или складку.
        // На зернистой фактуре встречные градиенты взаимно компенсируются.
        slope+=(delta-.5)*diff;
        axisVariation+=abs(delta-.5)*abs(diff);
        variation+=abs(diff);
        ring+=c*weight;
        mass+=weight;
    }
    float edge=lum(hi-lo);
    vec3 rgb=clamp(estimate,lo-.008,hi+.008);
    float detail=lum(rgb-ring/mass);
    float coherent=smoothstep(.26,1.05,length(slope)/(.035+variation));
    // Пятна палитры часто различаются по цвету при одинаковой яркости.
    // Чем меньше согласованность направления, тем меньше доверия к
    // такому цвету. Не переносим его через швы и прозрачные участки.
    float clean=(1.0-smoothstep(.021,.108,range2))*(1.0-coherent);
    // Повторяющиеся параллельные полосы дают малый суммарный уклон,
    // но различную энергию по осям. Сохраняем такие решётки и канавки.
    float stripe=abs(axisVariation.x-axisVariation.y)/(.01+variation);
    clean*=1.0-smoothstep(.045,.22,stripe);
    vec3 residual=rgb-ring/mass;
    vec3 chroma=residual-lum(residual);
    if(texturesOnly==0) rgb-=clean*(.62*chroma+.075*lum(residual));
    float gain=(1.0-smoothstep(.20,.52,edge))*(.14+.59*coherent)*(1.0-.58*clean);
    // Возвращаем локальный контраст вдоль складок и параллельных
    // линий до генерации mip-уровней. Не создаём выбросов за пределы
    // исходных четырёх текселей даже у светлой каймы.
    float ridge=max(coherent,smoothstep(.045,.22,stripe));
    float boost=ridge*(1.0-smoothstep(.095,.30,edge));
    float bump=clamp(detail*(gain+.38*boost),-.065,.065);
#ifdef RSE_WORLD_NET
    if(characterMode==2)bump*=.23;
#endif
    if(texturesOnly==0) rgb+=bump*clamp(rgb/max(.10,lum(rgb)),.48,1.4);
    rgb=clamp(rgb,lo-.009,hi+.009);
#ifdef RSE_WORLD_NET
    if(center.a>.995 && edge>.008 && edge<.65){
        vec2 texel=floor(gl_FragCoord.xy*.5);
        vec4 phases=texelFetch(predictions,ivec2(texel),0);
        ivec2 sub=ivec2(gl_FragCoord.xy)%2;
        float localPhase=phases[2*sub.y+sub.x];
        float target=lum(center.rgb)+localPhase;
        // Заменяем предсказанием только яркость. На случайном зерне
        // и контрастных знаках сохраняем безопасную кубическую оценку.
        float trust=(.36+.54*ridge)*(1.0-.78*clean)*(1.0-smoothstep(.32,.65,edge));
        if(characterMode!=0){
            trust=(.81+.17*ridge)*(1.0-.44*clean)*(1.0-smoothstep(.45,.65,edge));
        }
        // На втором масштабе переносим в основном фазу прядей и швов.
        // Для изолированных пятен достаточно кубической интерполяции.
        if(characterMode==2){
            float skin=smoothstep(.015,.12,center.r-center.b);
            trust*=mix(.18,.72,ridge)*(1.0-.51*skin);
        }
        float residualY=clamp(target-lum(rgb),-.065,.065);
        rgb=clamp(rgb+trust*residualY,lo-.012,hi+.012);
    }
#endif
#ifdef RSE_WORLD_NET
    if(texturesOnly==0) if(characterMode==0 && center.a>.995 && edge>.003 && edge<.18)
        rgb=contextSurface(gl_FragCoord.xy*.5/sz,sz,estimate,rgb,edge,ridge,clean,detail);
#endif
#ifdef RSE_WORLD_NET
    if(cleanFabric!=0 && center.a>.999 && characterMode!=2)
        rgb=filterFabric(gl_FragCoord.xy*.5/sz,1./sz,rgb,characterMode!=0);
#endif
    gl_FragColor=vec4(center.a==0.0?center.rgb:clamp(rgb,0.0,1.0),center.a);
}
)RSE"
