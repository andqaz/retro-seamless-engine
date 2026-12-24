/**
 * Контактные тени до захвата окна. Общий проход GLSL и HLSL использует
 * аппаратную глубину кадра и направление света из пирамиды цвета.
 * При отсутствии Z или пирамиды возвращает исходный цвет.
 */
R"ZPASS(
#ifdef RSE_DEPTH
#ifdef RSE_PYRAMID
// Широкая лампа даёт мягкую полутень. Согласованные отсчёты вдоль луча
// сохраняют плотное ядро тени, одиночный дальний отсчёт даёт слабый след.
float lightOcclusion(vec2 uv,vec2 ray,float z,float tilt,float softness){
    float a=localBlocker(uv,ray,z,tilt);
    float b=localBlocker(uv,ray*2.4,z,tilt*2.4);
    float c=localBlocker(uv,ray*5.6,z,tilt*5.6);
    float core=max(a,max(.91*b,.68*c));
    float penumbra=.45*a+.36*b+.19*c;
#ifdef RSE_DEPTH9
    // Изолированный дальний отсчёт не должен копировать силуэт.
    core=min(core,.26*core+.74*(min(a,b)+min(b,c)));
#endif
    return min(1.0,core*(1.0-softness)+penumbra*softness+.13*min(a+b,b+c));
}
#endif
vec4 depthLighting(vec2 uv) {
    vec4 raw=sampleAt(uv);
#ifdef RSE_PYRAMID
    if(haveDepth==0 || options.y<=0.0) return raw;
    float z=texture2D(sceneDepth,uv).r;
    if(options.w>0.5) {
        float value=clamp(log2(1.0+4096.0*(1.0-z))/12.0,0.0,1.0);
        return vec4(value,value,value,1.0);
    }
    if(z>=0.99999 || z<=0.00001) return raw;
    vec2 axis;
    vec3 front,back;
    // Уровень адаптации общий для соседних точек. В тёмной комнате
    // определяем направление даже у слабой лампы, сохраняя исходный чёрный.
    float room=luma(pyramidAt(uv,options.y+5.0).rgb);
    float sensitivity=1.0+12.0*(1.0-smoothstep(.035,.30,room));
    opposedLight(uv,sensitivity,axis,front,back);
    vec2 pixel=scale.xy;
    vec2 dx=vec2(pixel.x,0.0),dy=vec2(0.0,pixel.y);
    vec2 slope=vec2(reliefAxis(uv,dx,z).y,reliefAxis(uv,dy,z).y);
    vec3 normal=normalize(vec3(-clamp(slope/pixel,-3.0,3.0),1.6));
    vec2 ray=axis*pixel;
    float tilt=dot(slope,axis);
    // Продлеваем касательную плоскость приёмника, отбрасываем
    // разрывы глубины от близкого оружия и далёкого фона.
    float dist=clamp(.006/pixel.y,3.0,10.0);
    float softness=.22+.36*smoothstep(.09,.45,room);
    float shadow=lightOcclusion(uv,ray*dist,z,tilt*dist,softness);
    float contact=localBlocker(uv,dx*3.0,z,slope.x*3.0)+localBlocker(uv,-dx*3.0,z,-slope.x*3.0)
                 +localBlocker(uv,dy*3.0,z,slope.y*3.0)+localBlocker(uv,-dy*3.0,z,-slope.y*3.0);
    float facing=dot(normal.xy,axis);
    float reverseShadow=lightOcclusion(uv,-ray*dist,z,-tilt*dist,softness);
    float level=luma(raw.rgb);
    float weight=smoothstep(.007,.064,level)*(1.0-smoothstep(.72,.98,level));
    float fill=.095+.16*(1.0-normal.z);
    // Затеняем только вклад закрытой лампы. Встречный свет сохраняет свой цвет.
    vec3 visible=front*(1.0-shadow)+back*(1.0-reverseShadow);
    vec3 gain=fill*visible+.30*facing*(front*(1.0-shadow)-back*(1.0-reverseShadow));
    gain+=.23*(visible-luma(visible))-.46*(front*shadow+back*reverseShadow);
#ifdef RSE_DEPTH9
    // В стратегии граница крыши не является контактом с землёй.
    // Учитываем согласованные пробы и подавляем двусторонний ореол.
    float direction=abs(luma(front)-luma(back))/(.03+luma(front)+luma(back));
    gain+=.46*(front*shadow+back*reverseShadow)*(1.-direction);
    gain-=.026*clamp(contact-1.,0.,1.);
#else
    gain-=.105*min(contact,1.5);
#endif
    float strength=min(1.0,scale.z*2.8);
    raw.rgb+=raw.rgb*weight*clamp(gain,-.39,.49)*strength;
    raw.rgb=finishLight(raw.rgb,strength*weight);
#endif
    return raw;
}
#endif
)ZPASS"
