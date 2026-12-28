/**
 * Одна формула для GLSL и HLSL. Четыре соседних пикселя задают границы
 * локального контраста. Резкость ослабевает на контрастных силуэтах,
 * а направленное сглаживание действует преимущественно на диагоналях.
 */
#pragma once
namespace rse::enhance {
inline constexpr char kernel[]=
#include "detail_weights.inc"
#include "curves.inc"
#include "atmosphere_weights.inc"
R"RSE(
float luma(vec3 v) { return dot(v,vec3(0.299,0.587,0.114)); }
)RSE"
#include "incident.inc"
#include "material_response.inc"
#include "texture_cleanup.inc"
#include "geometry.inc"
#include "finish_light.inc"
#include "opposed_light.inc"
#include "depth_lighting.inc"
#include "environment.inc"
R"RSE(
#ifdef RSE_LIGHT_MAP
)RSE"
#include "directional_room.inc"
#include "studio_finish.inc"
#include "room_light.inc"
#include "light_space.inc"
#include "light_visibility.inc"
R"RSE(
#endif
)RSE"
#include "reconstruction.inc"
#include "pixel_grid.inc"
#include "contour.inc"
#include "silhouette.inc"
#include "neural_relief.inc"
#include "neural_resolve.inc"
#include "surface_resolve.inc"
#include "low_light.inc"
#include "clean_surface.inc"
#include "generative_frame.inc"
R"RSE(
vec4 enhance(vec2 uv,vec2 stepUV,vec3 strength,vec3 extra,vec4 finishFX) {
    vec2 x=vec2(stepUV.x,0.0), y=vec2(0.0,stepUV.y);
    vec4 src=sampleAt(uv);
    if(extra.z>0.5 && uv.x<0.5) return src;
    vec3 c=src.rgb;
    vec3 a=sampleAt(uv-x).rgb, b=sampleAt(uv+x).rgb;
    vec3 d=sampleAt(uv-y).rgb, e=sampleAt(uv+y).rgb;
    vec3 lo=min(c,min(min(a,b),min(d,e)));
    vec3 hi=max(c,max(max(a,b),max(d,e)));
    float contrast=luma(hi-lo);
    vec3 detail=c-0.25*(a+b+d+e);
    float mask=1.0-smoothstep(0.12,0.5,contrast);
    float fine=abs(luma(detail));
    float grain=smoothstep(0.012,0.068,fine);
    // При отключённых резкости, восстановлении и рельефе оставляем свет и сглаживание.
#ifdef RSE_DEPTH9
    // Предел инструкций ps_3_0. Для D3D9 очистку выполняет внешний проход D3D11.
    const bool cleanLight=false;
#else
    bool cleanLight=strength.x==0. && extra.x==0. && finishFX.x==0. && extra.y>0.;
#endif
    float gain=strength.x*mask*(0.72-0.62*grain);
    vec3 rgb=clamp(c+detail*gain,lo,hi);
    float dx=abs(luma(a-b)), dy=abs(luma(d-e));
    float diagonal=min(dx,dy)/(max(dx,dy)+0.001);
    float weight=strength.z*diagonal*smoothstep(0.08,0.35,contrast)*0.6;
    rgb=mix(rgb,0.25*(a+b+d+e),weight);
    float keep=0.0;
    float flatGuard=0.0;
#ifdef RSE_RECONSTRUCTION
    float structure=1.0;
#endif
#ifdef RSE_RECONSTRUCTION
    if(reconstruction>0) {
        vec4 around=vec4(luma(a),luma(b),luma(d),luma(e));
        float stroke=max(abs(luma(c)-0.5*(around.x+around.y))-dx,
                         abs(luma(c)-0.5*(around.z+around.w))-dy);
        keep=smoothstep(0.08,0.24,stroke);
        if(reconstruction==3) rgb+=gridCorner(uv,stepUV,c)-c;
        if(reconstruction==2
#ifdef RSE_CAPTURE
            && options.z==0
#endif
            && contrast>0.008 && contrast<0.55 && keep<1.0)
            rgb+=stabilize(uv,x,y,c,lo,hi,around);
    }
#endif
    if(extra.x>0.0 || finishFX.x+finishFX.y+finishFX.z>0.0
#ifdef RSE_RECONSTRUCTION
       || (finishFX.w>0.0 && reconstruction>0)
#endif
    ) {
        float value=luma(c);
        vec3 ul=sampleAt(uv-x-y).rgb, ur=sampleAt(uv+x-y).rgb;
        vec3 dl=sampleAt(uv-x+y).rgb, dr=sampleAt(uv+x+y).rgb;
        float high=max(max(luma(a),luma(b)),max(luma(d),luma(e)));
        float low=min(min(luma(a),luma(b)),min(luma(d),luma(e)));
        high=max(max(high,value),max(max(luma(ul),luma(ur)),max(luma(dl),luma(dr))));
        low=min(min(low,value),min(min(luma(ul),luma(ur)),min(luma(dl),luma(dr))));
        // Двухцветная граница глифа или спрайта не содержит полутонов.
        // Проверяем все девять значений, сохраняя плавные переходы на текстурах.
        vec4 crossY=vec4(luma(a),luma(b),luma(d),luma(e));
        vec4 cornerY=vec4(luma(ul),luma(ur),luma(dl),luma(dr));
        vec4 mid=max(min(crossY-low,high-crossY),min(cornerY-low,high-cornerY));
        float middle=max(min(value-low,high-value),max(max(mid.x,mid.y),max(mid.z,mid.w)));
        float spread=high-low;
        keep=max(keep,(1.0-smoothstep(0.02,0.18,middle/(spread+0.0001)))*smoothstep(0.060,0.110,spread));
#ifdef RSE_CAPTURE
        // Защищаем сглаженные буквы и соседние пиксели до смешивания света.
        // На мелкой пёстрой фактуре оставляем очистку, но снижаем локальный свет.
        if(cleanLight) {
            float brightInk=smoothstep(.48,.76,high)*smoothstep(.11,.27,spread);
            keep=max(keep,max(brightInk,smoothstep(.24,.42,spread)));
            if(keep>=.999)return src;
        }
#endif
        // На плоской заливке дальняя выборка может попасть в соседний глиф.
        // Не переносим на неё освещение и цвет из-за края силуэта.
#ifdef RSE_RECONSTRUCTION
        // Мелкие перепады (например, однородный градиент после квантования)
        // не должны включать или выключать целиком коррекцию освещения.
        if(reconstruction>0) structure=smoothstep(0.012,0.115,spread);
        else
#endif
        if(finishFX.z>0.0) flatGuard=smoothstep(0.0,0.35,finishFX.z)*(1.0-smoothstep(0.0,0.022,spread));
#ifdef RSE_CAPTURE
        [branch] if(options.z>0 && (extra.x>0 || finishFX.x>0 || cleanLight)) {
            return float4(renderGenerated(uv,c,a,b,d,e,lo,hi,crossY,cornerY,.25*(ul+ur+dl+dr),keep),src.a);
        }
#endif
        vec4 features=vec4(luma(detail),value-luma((ul+ur+dl+dr)*0.25),high-value,value-low);
        float du=abs(cornerY.x-cornerY.w),dv=abs(cornerY.y-cornerY.z);
        vec4 slopes=vec4(max(dx,dy),min(dx,dy),max(du,dv),min(du,dv));
#ifdef RSE_RECONSTRUCTION
        float residual=(reconstruction==1 || reconstruction==3)?recoverCurves(features,slopes):recoverDetail(features,slopes);
#else
        float residual=recoverDetail(features,slopes);
#endif
#ifdef RSE_RECONSTRUCTION
        if(!cleanLight && reconstruction>0 && finishFX.w>0.0)
            rgb+=0.57*finishFX.w*contourDelta(c,ul,ur,dl,dr,crossY,cornerY);
#endif
        float recovery=clamp(residual,-0.045,0.045);
        float guard=smoothstep(0.005,0.035,high-low)*(1.0-smoothstep(0.4,0.8,high-low));
        // Сдерживаем чрезмерное усиление зерна при одновременном повышении резкости.
        float detailGain=0.66-0.25*strength.x;
#ifdef RSE_RECONSTRUCTION
        // Восстанавливаем полосу вдоль уверенного контура. Ограничение
        // локальным диапазоном не даёт светлому ободку выйти за границу.
        if(reconstruction==1) {
            float arc=smoothstep(0.012,0.065,slopes.x-slopes.y)*(1.0-smoothstep(0.20,0.42,spread));
            detailGain+=1.05*arc*(1.0-grain);
            recovery=clamp(recovery,low-value,high-value);
        }
#endif
        rgb+=recovery*guard*extra.x*detailGain*(1.0-0.75*grain);
    }
    if(extra.y>0.0) {
        // Ширина окрестности нормирована к высоте кадра, чтобы при смене
        // разрешения не менялся видимый размер световых переходов.
        vec2 radius=stepUV*clamp(0.006/stepUV.y,2.0,14.0);
        vec2 rx=vec2(radius.x,0.0), ry=vec2(0.0,radius.y);
        vec3 nearby=(sampleAt(uv-rx).rgb+sampleAt(uv+rx).rgb+
                     sampleAt(uv-ry).rgb+sampleAt(uv+ry).rgb)*0.25;
        float level=luma(c);
        float ambient=luma(nearby);
        float local=clamp(level-ambient,-0.12,0.12);
        float protect=(1.0-smoothstep(0.26,0.68,contrast))*smoothstep(0.0,0.065,level);
        float lift=(0.92-0.95*level)*level*(1.0-level);
        // Свет распространяется по средним тонам, не усиливая шум фактуры.
        float shading=clamp(ambient-level,-0.20,0.20);
        float shaping=lift*1.14+local*0.14+shading*0.08;
#ifdef RSE_RECONSTRUCTION
        if(reconstruction>0) rgb+=localLight(c,mix(c,nearby,structure),extra.y*protect)-c;
        else
#endif
        rgb+=extra.y*protect*shaping*clamp(c/max(level,0.08),0.35,1.55);
    }
    if(finishFX.x+finishFX.y+finishFX.z>0.0) {
        // Локальная светотень из двух масштабов яркости. Без информации о глубине
        // корректируем только уже видимые переходы и блики.
        float unit=clamp(floor(1.0/(240.0*stepUV.y)+0.5),2.0,8.0);
        vec2 radius=stepUV*(finishFX.z>0.0?unit:clamp(0.003/stepUV.y,2.0,6.0));
        vec2 p=vec2(radius.x,radius.y),q=vec2(radius.x,-radius.y);
        vec3 p1=sampleAt(uv-p).rgb,p2=sampleAt(uv+p).rgb;
        vec3 q1=sampleAt(uv-q).rgb,q2=sampleAt(uv+q).rgb;
        float level=luma(c);
        float nearY=luma(a+b+d+e)*0.25;
        float surround=luma(p1+p2+q1+q2)*0.25;
#ifdef RSE_RECONSTRUCTION
        float baseY=mix(nearY,level,0.40);
        if(reconstruction>0) {
            vec4 ring=vec4(luma(p1),luma(p2),luma(q1),luma(q2));
            if(!cleanLight)rgb+=formDetail(level,baseY,ring,grain)*structure*(0.46*finishFX.w+0.54*extra.x);
        }
#endif
        if(finishFX.z>0.0) {
            // Повторно используем центр и два ближних кольца. Ещё восемь чтений
            // нужны только для объёмного света. Нет истории кадров и её шлейфа.
            vec2 sx=3.0*unit*x,sy=3.0*unit*y;
            vec4 midY=vec4(luma(sampleAt(uv-sx).rgb),luma(sampleAt(uv+sx).rgb),
                           luma(sampleAt(uv-sy).rgb),luma(sampleAt(uv+sy).rgb));
            vec3 nw=sampleAt(uv-5.0*p).rgb,se=sampleAt(uv+5.0*p).rgb;
            vec3 sw=sampleAt(uv-5.0*q).rgb,ne=sampleAt(uv+5.0*q).rgb;
            vec4 farY=vec4(luma(nw),luma(se),luma(sw),luma(ne));
            vec4 k0=clamp(level-vec4(luma(a),luma(b),luma(d),luma(e)),-0.24,0.24);
            vec4 k1=clamp(level-vec4(luma(p1),luma(p2),luma(q1),luma(q2)),-0.24,0.24);
            vec4 k2=clamp(level-midY,-0.24,0.24),k3=clamp(level-farY,-0.24,0.24);
            vec4 avg=vec4(0.25,0.25,0.25,0.25);
            vec4 bands=vec4(dot(k0,avg),dot(k1,avg),dot(k2,avg),dot(k3,avg));
            vec4 shifts=vec4(dot(abs(k0),avg),dot(abs(k1),avg),dot(abs(k2),avg),dot(abs(k3),avg));
            float shade=clamp(relight(bands,shifts),-0.08,0.08);
            // Согласованное изменение яркости на двух масштабах отличает
            // затенённую впадину от отдельного тёмного пикселя текстуры.
            vec4 outer=0.5*(k2+k3);
            float wideBand=dot(outer,avg);
            float agreement=abs(wideBand)/(0.001+0.5*(shifts.z+shifts.w));
#ifndef RSE_RECONSTRUCTION
            float volume=clamp(wideBand,-0.16,0.16)*agreement;
#endif
            // Учитываем рассеянный свет окружения на более широком радиусе.
            // Парные выборки уменьшают влияние одиночных ярких пикселей.
            vec3 skyLight=0.25*(sampleAt(uv-12.0*p).rgb+sampleAt(uv+12.0*p).rgb+
                                sampleAt(uv-12.0*q).rgb+sampleAt(uv+12.0*q).rgb);
            float indirect=luma(skyLight);
            float mid=0.5*(level+surround);
            float broad=clamp(mid-indirect,-0.17,0.17);
#ifdef RSE_RECONSTRUCTION
            // Управляем светом по сглаженной основе. Ближняя и дальняя
            // окрестности должны подтверждать впадину с обеих сторон.
            float offset=baseY-level;
            float recess=min(-bands.y,-wideBand)-offset;
            float contactShade=smoothstep(0.018,0.115,recess)*agreement;
            float form=clamp(wideBand+offset,-0.12,0.12);
            shade=shade*0.24+form*0.24*agreement+clamp(broad+0.5*offset,-0.14,0.14)*0.13;
            shade-=contactShade*min(0.041,0.17*baseY);
            shade*=1.0-0.70*grain;
#else
            shade=shade*0.46+volume*0.18+broad*0.15;
#endif
            // Ограничитель сохраняет детали теней и ослабляет поправку на границах UI.
            float protection=smoothstep(0.015,0.12,level)*(1.0-smoothstep(0.14,0.42,contrast));
            shade=clamp(shade,-0.23*level,0.34*(1.0-level));
            vec3 ambientRGB=0.25*(nw+se+sw+ne);
            float spill=smoothstep(0.16,0.52,luma(ambientRGB)-level);
            vec3 bounce=ambientRGB*spill*(1.0-level)*0.057;
            float reflected=smoothstep(0.07,0.47,indirect)*smoothstep(0.01,0.12,level);
            bounce+=skyLight*reflected*0.064*(1.0-level);
#ifdef RSE_RECONSTRUCTION
            protection*=structure;
#endif
#ifdef RSE_CAPTURE
            // Отражённая составляющая не должна дублировать вклад пирамиды.
            bounce*=.42;
#endif
            rgb+=finishFX.z*protection*(shade*clamp(c/max(level,0.07),0.45,1.45)+bounce);
        }
        float band=mix(nearY,level,0.5)-surround;
        float safe=(1.0-smoothstep(0.13,0.40,contrast))*smoothstep(0.02,0.15,level);
        float shape=clamp(band,-0.08,0.08)*safe;
#ifdef RSE_RECONSTRUCTION
        shape*=structure;
#endif
        rgb+=shape*finishFX.x*0.40*(1.0-0.65*grain);
        vec3 radiance=(p1*smoothstep(0.72,1.0,luma(p1))+p2*smoothstep(0.72,1.0,luma(p2))+
                       q1*smoothstep(0.72,1.0,luma(q1))+q2*smoothstep(0.72,1.0,luma(q2)))*0.25;
        float glint=smoothstep(0.50,0.9,level)*smoothstep(0.015,0.15,level-surround);
#ifdef RSE_RECONSTRUCTION
        radiance*=structure;
        glint*=structure;
#endif
        rgb+=finishFX.y*(1.0-rgb)*(0.28*glint*c+0.11*radiance)*(1.0-smoothstep(0.26,0.6,contrast));
    }
    vec3 incident=vec3(0.0,0.0,0.0);
#ifdef RSE_PYRAMID
    if(options.y>0.0) {
        vec3 chroma=vec3(0.0,0.0,0.0);
#if defined(RSE_DEPTH) && defined(RSE_RECONSTRUCTION)
        // При готовом освещении мира восемь выборок поиска ламп не нужны.
        if(anchoredLight==0)
#endif
            incident=incidentLight(uv,chroma);
#ifndef RSE_DEPTH
        // Цветовой захват не даёт мировой позиции. Не поворачиваем
        // рельеф и освещение пикселей за яркими участками экрана.
        incident.xy=vec2(0.0,0.0);
#endif
        rgb=environmentLight(uv,c,rgb,contrast,grain,extra.y,finishFX.xyz,incident,chroma);
    }
#endif
#ifdef RSE_LIGHT_MAP
    if(haveDepth!=0 && anchoredLight!=0 && contrast>.036 && finishFX.w>0.0){
        float cut;
        vec4 boundary=silhouetteCoverage(uv,x,y,a,b,d,e,cut);
        float blend=smoothstep(.018,.11,contrast)*min(1.0,finishFX.w+strength.z);
        // Сохраняем освещение поверхности, заменяем только вклад резкости.
        vec3 ownLight=localLight(c,c,extra.y);
        rgb=mix(rgb,ownLight,.34*cut)+blend*.24*(boundary.rgb-boundary.a*c);
        keep*=1.0-cut;
    }
#endif
    float grey=luma(rgb);
    rgb+=(rgb-vec3(grey,grey,grey))*strength.y*0.32;
    // Однотонная поверхность может принимать тень. Защищаем её от
    // цветовых ореолов, сохраняя отклик по глубине. Контуры текста
    // защищены от обоих проходов даже при наличии карты глубины.
    rgb=mix(rgb,c,max(keep,flatGuard));
#ifdef RSE_DEPTH
    if(haveDepth==0)
#endif
        keep=max(keep,flatGuard);
    bool applyGeometry=!cleanLight;
#ifdef RSE_DEPTH
    // При нулевой резкости сохраняем тени из Z-буфера.
    applyGeometry=applyGeometry || haveDepth!=0;
#endif
    if(applyGeometry && finishFX.w>0.0) rgb=geometryEnhance(uv,x,y,c,rgb,detail,dx,dy,finishFX.w,incident);
#ifdef RSE_RECONSTRUCTION
#ifdef RSE_CAPTURE
    // Ограничиваем повторное осветление ярких материалов, сохраняя цвет
    // и локальную структуру. Пиксельный режим не использует пирамиду.
    if(options.y>0.0) {
        float gain=max(luma(rgb)-luma(c),0.0);
        rgb-=min(rgb,vec3(gain,gain,gain))*(.36+.32*smoothstep(.45,.86,luma(c)))*min(1.0,extra.y+finishFX.z);
    }
#endif
#ifdef RSE_CAPTURE
    if(options.z>0)rgb=neuralFinish(uv,c,rgb,lo,hi,contrast,extra.y,finishFX,diagonal,vec4(luma(b),luma(a),luma(e),luma(d)));
#endif
    if(reconstruction>0) rgb=preserveHighlights(c,rgb);
#endif
#ifdef RSE_LIGHT_MAP
    if(haveDepth!=0 && roomScale.w>0.0){
        // В этом проходе интерфейс ещё не нарисован. Защита штрихов уже
        // применена выше. Повторное восстановление цвета после расчёта
        // тени оставляет яркий пунктир на границе контакта с полом.
        rgb=applyRoomLight(uv,texture2D(sceneDepth,uv).r,c,rgb,extra.y);
        keep=0.0;
    }
    if(hasLightMap!=0)rgb=shadeReceiver(uv,texture2D(sceneDepth,uv).r,rgb,extra.y);
#endif
#ifdef RSE_CAPTURE
    // При превышении бюджета GPU смена фильтра не должна давать вспышку.
    if(options.y>0. && reconstruction!=3)
    {
        float3 delta=rgb-c;
        float tone=luma(delta);
        rgb=c+clamp(tone*.19,-.018,.018)+clamp(delta-tone,-.022,.022);
    }
#endif
#ifdef RSE_CAPTURE
    if(options.w>0. && options.z>0.)
        rgb+=screenBounce(irradianceMap.SampleLevel(diffuseSampler,uv,0),c,contrast,extra.y);
#endif
#ifndef RSE_DEPTH9
    // Одиночный штрих на однородном фоне не образует шумовую фактуру.
    float variation=smoothstep(.003,.028,dx+dy);
#ifdef RSE_LIGHT_MAP
    if(haveDepth!=0 && roomScale.w>0.0)
        rgb=studioFinish(c,a,b,d,e,rgb,strength.z,contrast);
    else
#endif
    rgb=cleanSurface(c,a,b,d,e,rgb,variation*(cleanLight?1.:0.)+variation*min(1.,strength.x*3.+extra.x+finishFX.x*3.));
#endif
    return vec4(clamp(mix(rgb,c,keep),0.0,1.0),src.a);
}
)RSE";
}
