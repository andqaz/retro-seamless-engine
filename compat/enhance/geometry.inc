/**
 * Экранная коррекция силуэтов для общего ядра RSE. Сравнивает наклон
 * контура на двух масштабах. В WGL дополнительно использует глубину сцены.
 * Вершины и порядок рисования игры остаются неизменными.
 */
R"GEO(
#ifdef RSE_DEPTH
#ifndef RSE_DEPTH9
uniform sampler2D sceneDepth;
uniform int haveDepth;
#endif
vec2 reliefAxis(vec2 uv, vec2 dir,float centerZ) {
    // Для плоскости глубина после проекции линейна в экранных координатах.
    // Складываем встречные разности до ограничителя, отбрасываем разрывы.
    float a=texture2D(sceneDepth,uv-dir).r;
    float b=texture2D(sceneDepth,uv+dir).r;
    vec2 slope=vec2(a-centerZ,b-centerZ)/max(1.0-centerZ,0.00012);
    float jump=max(abs(slope.x),abs(slope.y));
    float same=1.0-smoothstep(0.14,0.45,jump);
    // Ближняя сторона даёт устойчивую производную у границы двух объектов.
    float tilt=abs(slope.x)<abs(slope.y)?-slope.x:slope.y;
    float bend=slope.x+slope.y;
#if defined(RSE_LIGHT_MAP) || defined(RSE_DEPTH9)
    // Односторонняя ступень глубины не является вогнутой поверхностью.
    // На границе оставляем наклон непрерывной стороны, но исключаем
    // ложную кривизну даже при небольшом отрыве модели от стены.
    float asymmetric=abs(abs(slope.x)-abs(slope.y));
    bend*=1.0-smoothstep(.012,.065,asymmetric);
#endif
    float curve=same*clamp(bend*7.5,-1.0,1.0);
    return vec2(curve,tilt*same);
}
// Сравниваем глубину с продолжением касательной плоскости. Ограничение
// дальности не даёт близким силуэтам оставлять ореол на далёкой стене.
float localBlocker(vec2 uv,vec2 offset,float z,float expected) {
    float sampleZ=texture2D(sceneDepth,uv+offset).r;
#ifndef RSE_DEPTH9
    // За краем экрана нет информации о препятствиях. Не растягиваем край буфера.
    vec2 pos=uv+offset;
    if(min(pos.x,pos.y)<=0. || max(pos.x,pos.y)>=1. || sampleZ<=0. || sampleZ>=1.)return 0.;
#endif
    float gap=(z-sampleZ)/max(1.0-z,0.00012)+expected;
    return smoothstep(0.012,0.095,gap)*(1.0-smoothstep(0.105,0.25,gap));
}
#endif
)GEO"
#include "contact.inc"
R"GEO(
vec3 geometryEnhance(vec2 uv,vec2 x,vec2 y,vec3 c,vec3 result,vec3 detail,float dx,float dy,float strength,vec3 incident) {
    float scaleG=clamp(floor(0.004/y.y+0.5),2.0,9.0);
    vec2 sx=x*scaleG,sy=y*scaleG;
    vec4 wide=vec4(luma(sampleAt(uv-sx).rgb),luma(sampleAt(uv+sx).rgb),
                   luma(sampleAt(uv-sy).rgb),luma(sampleAt(uv+sy).rgb));
    // Прямые линии и однопиксельные штрихи не должны расширяться.
    float turn=min(dx,dy)/(0.001+max(dx,dy));
    float slope=min(abs(wide.x-wide.y),abs(wide.z-wide.w));
    float corner=smoothstep(0.025,0.14,min(dx,dy))*smoothstep(0.02,0.10,slope)*turn;
    float level=luma(c);
    vec4 delta=wide-level;
    vec4 trust=1.0-smoothstep(0.055,0.19,abs(delta));
    float bend=-dot(delta,trust)*0.25;
    float safe=1.0-smoothstep(0.06,0.24,max(dx,dy));
    float shape=clamp((bend-0.65*luma(detail))*0.38,-0.022,0.022);
#ifdef RSE_DEPTH
    if(haveDepth!=0) {
#ifdef RSE_LIGHT_MAP
        if(amount.x==0. && amount.w==0. && finishing.x==0.){shape=0.;corner=0.;}
#endif
        float z=texture2D(sceneDepth,uv).r;
        float valid=smoothstep(0.01,0.25,z)*(1.0-smoothstep(0.9998,1.0,z));
#ifdef RSE_LIGHT_MAP
        // При мировом освещении нормаль уже вычисляется для материала.
        // Не оцениваем вторую нормаль по дальнему кольцу через силуэт.
        if(anchoredLight!=0 && contactStage==2){
            float contact=contactAt(uv,z)*smoothstep(.06,.28,level);
            shape=shape*.55-.046*valid*contact;
        }else
#endif
        {
            vec2 ax=reliefAxis(uv,sx,z),ay=reliefAxis(uv,sy,z);
            vec2 diagA=reliefAxis(uv,(sx+sy)*1.8,z),diagB=reliefAxis(uv,(sx-sy)*1.8,z);
            float curvature=ax.x+ay.x+diagA.x+diagB.x;
            // Оценка нормали по двум масштабам обратной глубины. Диагонали
            // стабилизируют свет на границах граней без дополнительных выборок.
            vec2 broad=vec2(diagA.y+diagB.y,diagA.y-diagB.y)/3.6;
            vec2 grad=mix(vec2(ax.y,ay.y),broad,0.36)/max(1.55*sy.y,0.001);
            vec2 micro=vec2(wide.x-wide.y,wide.z-wide.w);
            micro*=trust.xz*trust.yw;
            vec3 normal=normalize(vec3(-clamp(grad,-2.5,2.5)+micro*2.8,1.0));
            // При неоднозначном направлении переходим к рассеянному свету.
            vec3 key=normalize(vec3(incident.xy,0.82));
            float diffuse=incident.z*(dot(normal,key)-key.z);
            float contact=max(0.0,-curvature);
            vec2 reach=vec2(ax.y,ay.y)*4.0;
            float occlusion;
#ifdef RSE_RECONSTRUCTION
            if(contactStage==2) {
                // Не удваиваем уже запечённое затемнение на тёмных участках.
                occlusion=2.0*contactAt(uv,z)*smoothstep(0.06,0.28,level);
            } else
#endif
#ifdef RSE_DEPTH9
            occlusion=localBlocker(uv,sx,z,ax.y)+localBlocker(uv,-sx,z,-ax.y)
                     +localBlocker(uv,sy,z,ay.y)+localBlocker(uv,-sy,z,-ay.y);
#else
            occlusion=localBlocker(uv,4.0*sx,z,reach.x)
                           +localBlocker(uv,-4.0*sx,z,-reach.x)
                           +localBlocker(uv,4.0*sy,z,reach.y)
                           +localBlocker(uv,-4.0*sy,z,-reach.y);
#endif
#ifdef RSE_DEPTH9
            // На D3D9 нет отдельной карты контактов. Дополняем осевые выборки
            // проверкой вдоль локального света с двумя длинами луча.
            vec2 toward=incident.xy*vec2(sx.x,sy.y);
            float tilt=dot(incident.xy,vec2(ax.y,ay.y));
            float direct=max(localBlocker(uv,2.0*toward,z,2.0*tilt),
                             0.6*localBlocker(uv,5.0*toward,z,5.0*tilt));
            // Не усиливаем фоновое затенение на стороне, обращённой к лампе.
            // Направленная составляющая появляется только за преградой.
            // Дальние осевые пробы давали тёмный ободок вокруг техники.
            // Оставляем направленную тень и слабый контакт только у основания.
            occlusion=.12*min(occlusion,1.0)+1.42*direct*incident.z;
            shape=0.;
            corner=0.;
#endif
            float response=0.095*diffuse+0.034*curvature-0.017*contact;
            response-=min(occlusion,2.0)*min(0.026+0.032*incident.z,0.19*level);
            shape=shape*0.55+valid*clamp(response,-0.115,0.085);
        }
    }
#endif
    float light=shape*safe*smoothstep(0.02,0.18,level)*(1.0-smoothstep(0.78,1.0,level));
    vec3 shaded=result+light*clamp(c/max(level,0.08),0.45,1.5);
    return mix(result,shaded-0.48*corner*detail,strength);
}
)GEO"
