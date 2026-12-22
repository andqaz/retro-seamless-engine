/**
 * Контактное затенение WGL в половинном разрешении по каждой оси.
 * В G и B хранится глубина для подавления ореолов при обратном наложении.
 * История используется только на стабильных поверхностях одинаковой глубины.
 */
R"CONTACT(
#if defined(RSE_DEPTH) && defined(RSE_RECONSTRUCTION)
uniform int anchoredLight;
#ifdef RSE_LIGHT_MAP
uniform int hasLightMap;
#endif
uniform sampler2D contactMap;
uniform int contactStage;
vec4 contactField(vec2 uv,vec2 pixel) {
    float z=texture2D(sceneDepth,uv).r;
    vec2 stepX=vec2(pixel.x,0.0)*2.0,stepY=vec2(0.0,pixel.y)*2.0;
    vec2 slope=vec2(reliefAxis(uv,stepX,z).y,reliefAxis(uv,stepY,z).y);
    // На среднем кольце берём диагонали. Вдоль каждого направления
    // один блокирующий объект учитывается один раз, даже если он широк.
    vec4 axial=vec4(0.0);
    vec4 diagonal=vec4(0.0);
    for(int i=1;i<=3;i++) {
        if(anchoredLight!=0 && i==3)break;
        float r=i==2?3.0:float(i*i);
        vec2 a=i==2?vec2(r,r):vec2(r,0.0);
        vec2 b=vec2(-a.y,a.x);
        vec2 x=a*pixel*2.0,y=b*pixel*2.0;
        float dx=dot(a,slope),dy=dot(b,slope);
        vec4 hit=vec4(localBlocker(uv,x,z,dx),localBlocker(uv,-x,z,-dx),
                      localBlocker(uv,y,z,dy),localBlocker(uv,-y,z,-dy));
        if(i==2) diagonal=hit;
        else axial=max(axial,hit*(i==1?1.0:0.5));
    }
    // При освещении мира оставляем только короткую контактную составляющую.
    if(anchoredLight!=0){
        float local=dot(axial+.36*diagonal,vec4(.15));
        return vec4(min(1.0,local),floor(z*255.0)/255.0,fract(z*255.0),1.0);
    }
    vec2 oblique=pixel*12.0;
    vec2 other=vec2(-oblique.x,oblique.y);
    float da=6.0*(slope.x+slope.y),db=6.0*(slope.y-slope.x);
    vec4 outer=vec4(localBlocker(uv,oblique,z,da),localBlocker(uv,-oblique,z,-da),
                    localBlocker(uv,other,z,db),localBlocker(uv,-other,z,-db));
    diagonal=max(diagonal,0.48*outer);
    // Короткий веер лучей к источнику текущего кадра, согласованный с
    // нормалью geometryEnhance. Расхождение лучей растёт с удалением от
    // точки контакта. За пределами видимой геометрии тень не продолжается.
    vec3 incident=vec3(0.0,0.0,0.0);
#ifdef RSE_PYRAMID
    if(options.y>0.0) {
        vec3 chroma;
        incident=incidentLight(uv,chroma);
    }
#endif
    vec2 ray=incident.xy;
    vec2 across=vec2(ray.y,-ray.x);
    float stride=clamp(0.0037/pixel.y,2.0,8.0);
    vec3 visibility=vec3(1.0,1.0,1.0);
    for(int j=1;j<=3;j++) {
        float distancePx=stride*float(j*j);
        vec2 center=ray*distancePx;
        vec2 width=across*(0.7+0.17*distancePx);
        vec2 left=center-width,right=center+width;
        vec3 hit=vec3(localBlocker(uv,pixel*left,z,dot(slope,left)*0.5),
                      localBlocker(uv,pixel*center,z,dot(slope,center)*0.5),
                      localBlocker(uv,pixel*right,z,dot(slope,right)*0.5));
        visibility=min(visibility,1.0-hit*(1.20-0.22*float(j)));
    }
    float direct=1.0-dot(visibility,vec3(0.25,0.50,0.25));
    float diffuse=min(1.0,dot(axial+0.90*diagonal,vec4(0.23)));
    // Отдельные доли видимости для рассеянного и прямого света. Если
    // источник не перекрыт, он частично заполняет контактную тень.
    float shadow=mix(diffuse,0.36*diffuse+0.64*direct,incident.z);

    if(reconstruction==2) {
        vec3 last=texture2D(contactMap,uv).rgb;
        float delta=abs(last.g+last.b/255.0-z)/max(1.0-z,0.0003);
        float diff=abs(luma(historyAt(uv).rgb)-luma(sampleAt(uv).rgb));
        float trust=1.0-smoothstep(0.005,0.05,max(delta,diff));
        // Свет или преграда могут перемещаться, пока сам приёмник остаётся
        // на месте. Сравнение одной лишь глубины здесь сохраняло старую тень.
        trust*=1.0-smoothstep(0.018,0.075,abs(last.r-shadow));
        shadow=mix(shadow,last.r,0.45*trust);
    }
    return vec4(shadow,floor(z*255.0)/255.0,fract(z*255.0),1.0);
}
float contactAt(vec2 uv,float z) {
    vec3 field=texture2D(contactMap,uv).rgb;
    float dz=abs(field.g+field.b/255.0-z)/max(1.0-z,0.0003);
    return field.r*(1.0-smoothstep(0.015,0.12,dz));
}
#endif
)CONTACT"
