/**
 * Свет для RTS поверх кадра D3D. Фильтрует компактные источники на пирамиде
 * текущего кадра. Не использует историю, силуэты из глубины и контурную резкость.
 */
R"(
Texture2D emissionRTS : register(t11);
float4 strategyLight(float2 uv) {
    float4 src=sampleAt(uv);
    if(scale.w>.5 && uv.x<.5)return src;
    float panel=options.w>2.5?uv.y:uv.x;
    float mask=options.w>2.5?1-smoothstep(.70,.76,panel):1-smoothstep(.715,.735,panel);
    mask*=smoothstep(.052,.083,uv.y);
    if(options.w>2.5)mask*=1-smoothstep(.60,.66,uv.x)*(1-smoothstep(.18,.22,uv.y));
    if(mask<=0 || options.y<=0)return src;
    float3 c=src.rgb;
    float4 lightField=emissionRTS.SampleLevel(diffuseSampler,uv,0);
    if(lightField.a<.99)return src;
    float3 energy=lightField.rgb;
    // Сохраняем чёрную точку тумана войны и исходный цвет вне пятна света.
    float y=luma(c);
    float diffuse=smoothstep(.018,.095,y)*scale.z*finishing.y;
    // Компрессия пиков сохраняет цвет огня и раскрывает свет на соседней земле.
    float3 incoming=energy*diffuse*(24.0+12.0*c);
    float3 incident=incoming/(1.0+incoming*2.15);
    float heat=max(0,energy.r-energy.b);
    incident.gb+=float2(.31,.09)*smoothstep(.002,.12,heat*diffuse*9)*smoothstep(.47,.95,c.r);
    // Узкий блик только на гладких светлых гребнях с холодным оттенком.
    float tint=max(c.r,max(c.g,c.b))-min(c.r,min(c.g,c.b));
    float metal=smoothstep(.43,.68,y)*(1-smoothstep(.09,.22,tint))*smoothstep(-.03,.05,c.b-c.r);
    float3 reflection=0;
    if(metal>0){
        float nearY=luma(pyramidAt(uv,1.35).rgb);
        float farY=luma(pyramidAt(uv,3.3).rgb);
        float ridge=smoothstep(.025,.14,nearY-farY)*(1-smoothstep(.19,.34,nearY-farY));
        // Отклоняем выборку окружения по нормали сглаженной яркости.
        float2 slope=float2(luma(pyramidAt(uv+float2(3*scale.x,0),1.35).rgb),luma(pyramidAt(uv+float2(0,3*scale.y),1.35).rgb))-nearY;
        float2 offset=scale.xy*(float2(0,-18)+clamp(slope*620,-38.,38.));
        float3 env=pyramidAt(clamp(uv+offset,float2(.01,.08),options.w>2.5?float2(.99,.69):float2(.78,.99)),3.2).rgb;
        float gloss=metal*ridge*(1-smoothstep(.015,.065,abs(y-nearY)))*finishing.w;
        reflection=gloss*(float3(.29,.35,.42)+env*.94);
    }
    // Не заливаем светом маркеры выделения и полосы здоровья над техникой.
    mask*=1-smoothstep(.30,.57,c.g-max(c.r,c.b));
    return float4(c+mask*(1-c)*saturate(incident+reflection),src.a);
}
)"
