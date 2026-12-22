/**
 * Восстановление SDR-кадра на GPU для WGL и оконного D3D11.
 * История содержит только предыдущий исходный кадр. Ошибка соответствия,
 * разрыв глубины и контрастная графика уменьшают вклад истории до нуля.
 */
R"RSE(
#ifdef RSE_RECONSTRUCTION
vec3 linearSDR(vec3 c) {
    return mix(c/12.92,pow((c+0.055)/1.055,vec3(2.4,2.4,2.4)),step(0.04045,c));
}
vec3 encodedSDR(vec3 c) {
    c=clamp(c,0.0,1.0);
    return mix(12.92*c,1.055*pow(c,vec3(0.416667,0.416667,0.416667))-0.055,step(0.0031308,c));
}
vec3 localLight(vec3 color,vec3 ambient,float intensity) {
    vec3 base=linearSDR(color);
    float y=luma(base);
    float surround=luma(linearSDR(ambient));
    float difference=clamp((y-surround)/(0.08+y+surround),-0.6,0.6);
    float gain=(0.52+0.22*difference)*(1.0-smoothstep(0.19,0.78,y));
    return encodedSDR(base*(1.0+intensity*gain));
}

float patchError(vec2 p,vec2 x,vec2 y,vec3 c,vec4 neighbors) {
    vec4 previous=vec4(luma(historyAt(p-x).rgb),luma(historyAt(p+x).rgb),
                       luma(historyAt(p-y).rgb),luma(historyAt(p+y).rgb));
    vec3 diff=abs(historyAt(p).rgb-c);
    return dot(abs(previous-neighbors),vec4(0.125,0.125,0.125,0.125))
           +0.5*max(diff.r,max(diff.g,diff.b));
}
vec3 stabilize(vec2 uv,vec2 x,vec2 y,vec3 c,vec3 low,vec3 high,vec4 neighbors) {
    // Поиск в кресте радиусом один пиксель. Неоднозначные и быстрые движения
    // оставляем пространственному проходу. Не накапливаем результат рекурсивно.
    vec2 best=uv;
    float error=patchError(uv,x,y,c,neighbors);
    float runner=1.0;
    for(int i=0;i<4;i++) {
        vec2 p=uv+(i==0?x:i==1?-x:i==2?y:-y);
        float score=patchError(p,x,y,c,neighbors)+0.002;
        if(score<error) { runner=error; error=score; best=p; }
        else runner=min(runner,score);
    }
    float trust=(1.0-smoothstep(0.009,0.048,error))*smoothstep(0.001,0.012,runner-error);
#ifdef RSE_DEPTH
    if(haveDepth!=0) {
        float z=texture2D(sceneDepth,uv).r;
        float lastZ=texture2D(priorDepth,best).r;
        trust*=1.0-smoothstep(0.012,0.075,abs(lastZ-z)/max(1.0-z,0.0002));
    }
#endif
    vec3 previous=clamp(historyAt(best).rgb,low,high);
    return (previous-c)*(0.36*trust);
}
#endif
)RSE"
