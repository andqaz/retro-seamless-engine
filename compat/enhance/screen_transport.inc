/**
 * Экранный вариант Lumen 2 для NeuralPass. Оценивает относительную глубину
 * по рельефу сети и двум кольцам яркости, переносит цвет через видимые
 * поверхности. Четверть разрешения по каждой оси, без чтения GPU на CPU.
 */
R"NN(
float4 screenTransport(float2 uv,float centerY,float4 nearY,float4 farY,float relief,float metal,float roughness,out float4 normalRM,out float4 lightField) {
    float4 heights=lerp(nearY,farY,.58)-centerY;
    float4 depth=-clamp(heights,-.18,.18)*(.55+.85*relief);
    float3 normal=normalize(float3((depth.xz-depth.yw)*2.4,1.));
    float2 radius=scale.xy*clamp(.036/max(scale.x,scale.y),24.,64.);
    // Локальная нормаль по двум масштабам. У силуэтов и мелкого шума
    // направления расходятся, поэтому ослабляем спекулярный отклик.
    float2 slope=nearY.yw-nearY.xz;
    float2 broadSlope=farY.yw-farY.xz;
    float aligned=saturate(dot(slope,broadSlope)/(.001+length(slope)*length(broadSlope)));
    float3 microNormal=normalize(float3((slope+.28*broadSlope)*(1.4+relief),1.));
    normalRM=float4(.5+.5*microNormal.xy*(.54+.46*aligned),roughness,metal);
    float3 bounce=0;
    float3 diffusion=0;
    float shade=0;
    float total=0;
    float2 direction=0;
    float3 indirect=0;
    float occlusion=0;
    float visibility=0;
    float2 localAxis=0;
    float localPower=0;
    float3 localRadiance=0;
    float3 ambient=current.SampleLevel(smoothSampler,uv,6.5).rgb;
    [unroll] for(int i=0;i<8;++i) {
        float2 dir=i==0?float2(1,0):i==1?float2(-1,0):i==2?float2(0,1):i==3?float2(0,-1):
            i==4?float2(.707,.707):i==5?float2(-.707,.707):i==6?float2(-.707,-.707):float2(.707,-.707);
        float2 ray=dir*radius;
        float3 source=current.SampleLevel(smoothSampler,uv+ray,4.7).rgb;
        float3 mid=current.SampleLevel(smoothSampler,uv+ray*.4,3.4).rgb;
        // Протяжённый источник и две точки на пути к нему. Сравниваем
        // с плавным уклоном, чтобы не затемнять равномерный градиент стены.
        float3 distant=current.SampleLevel(smoothSampler,uv+ray*2.65,6.).rgb;
        // Улавливаем узкие лампы, исчезающие на дальних уровнях пирамиды.
        float3 core=current.SampleLevel(smoothSampler,uv+ray*.23,2.65).rgb;
        float excess=max(0.,y(core)-max(y(ambient),centerY));
        float transmission=smoothstep(-.14,.02,y(mid)-.6*centerY);
        diffusion+=core*excess*transmission*smoothstep(.22,.68,max(core.r,max(core.g,core.b)));
        // Учитываем лампы в тёмных помещениях относительно уровня адаптации.
        float contrastLight=(y(source)+.65*y(distant)+.35*y(core)-2.*y(ambient))/(.065+y(ambient));
        float weightLight=smoothstep(.04,.8,contrastLight)*transmission;
        localAxis+=dir*weightLight;
        localPower+=weightLight;
        localRadiance+=weightLight*(source+.65*distant+.35*core);
        float midY=y(mid);
        float lum=y(source);
        float farYard=y(distant);
        // Светлая нейтральная стена даёт слабое отражение даже у тёмного грунта.
        float tintRange=max(distant.r,max(distant.g,distant.b))-min(distant.r,min(distant.g,distant.b));
        float emitter=max(smoothstep(.09,.32,tintRange),smoothstep(.73,.98,farYard));
        float power=smoothstep(.04,.31,farYard-y(ambient))*(.16+.94*emitter);
        float obstacle=max(lerp(centerY,farYard,.38)-lum,lerp(centerY,farYard,.15)-midY);
        float block=smoothstep(.029,.17,obstacle)*smoothstep(.02,.14,centerY);
        float incidence=saturate(.64*normal.z+dot(normal.xy,dir));
        indirect+=power*(1.-block)*incidence*distant;
        occlusion+=power*block;
        visibility+=power;
        direction+=dir*power;
        // Отделяем яркий источник от собственного цвета грунта и стен.
        float peak=max(source.r,max(source.g,source.b));
        float strength=smoothstep(.10,.50,peak)*smoothstep(.008,.16,lum-min(centerY,y(ambient)));

        float horizon=smoothstep(.018,.145,min(centerY,lum)-y(mid));
        strength*=.28+.82*max(smoothstep(.07,.27,peak-min(source.r,min(source.g,source.b))),smoothstep(.72,.98,lum));
        direction+=dir*strength;
        float facing=saturate(.62*normal.z+dot(normal.xy,dir));
        float3 tint=source-.65*(ambient-y(ambient))+clamp(mid-y(mid),-.18,.18)*.24;
        bounce+=strength*facing*(1.-horizon)*tint;
        shade+=strength*horizon;
        total+=strength;
    }
    float cavity=smoothstep(.018,.14,max(min(-depth.x,-depth.y),min(-depth.z,-depth.w)));
    float facingLight=dot(normal.xy,direction)/(.45+total+visibility);
    float contact=saturate(.48*cavity+1.6*shade/(.6+total)+max(-facingLight,0.)*.82);
    // Ищем преграды только на пути к доминирующему источнику.
    // При встречном освещении направление ненадёжно, оставляем рассеянный свет.
    float axisLength=length(direction);
    float coherence=axisLength/(.28+total+visibility);
    float2 axis=radius*direction/max(.001,axisLength);
    float receiver=y(current.SampleLevel(smoothSampler,uv,2.2).rgb);
    float front=y(current.SampleLevel(smoothSampler,uv+axis*.18,2.4).rgb);
    float ridge=y(current.SampleLevel(smoothSampler,uv+axis*.49,3.1).rgb);
    float lamp=y(current.SampleLevel(smoothSampler,uv+axis*1.22,4.1).rgb);
    // Относительная высота нужна для слабого света. На равномерном
    // градиенте обе точки лежат на луче, затемнения быть не должно.
    float obstruction=max(lerp(receiver,lamp,.147)-front,lerp(receiver,lamp,.402)-ridge);
    float penumbra=smoothstep(.035,.24,obstruction/(.14+receiver+lamp*.35));
    // Яркий предмет на ровной плоскости не должен создавать тёмное кольцо.
    float blocker=smoothstep(.009,.078,receiver-min(front,ridge));
    float projected=blocker*penumbra*smoothstep(.09,.61,coherence)*smoothstep(.01,.19,lamp-receiver);
    // У границы объектов фон не должен получать тень переднего плана.
    float back=y(current.SampleLevel(smoothSampler,uv-axis*.18,2.4).rgb);
    float continuity=1.-smoothstep(.035,.15,abs(back-receiver));
    contact+=projected*.86*continuity;
    float3 radiance=bounce/(1.25+total)+diffusion*.24;
    radiance+=max(facingLight,0.)*float3(.32,.36,.42);
    // Оттенок источника учитываем относительно окружения, чтобы
    // окрашенный грунт не служил лампой для всего поля зрения.
    float3 broad=indirect/(.8+visibility);
    radiance+=max(0.,broad-.42*y(broad)-.22*(ambient-y(ambient)));
    // Сохраняем направление с учётом согласованности источников.
    float2 fieldAxis=direction+localAxis;
    float confidence=length(fieldAxis)/(.12+total+visibility+localPower);
    float2 lightAxis=fieldAxis/max(.16,length(fieldAxis));
    float energy=saturate((total+visibility)*.72+localPower*.68);
    lightField=float4(.5+.5*lightAxis,energy*(1.-projected),saturate(confidence));
    // Цвет света сохраняется только при избытке энергии относительно среды.
    float3 reflected=localRadiance/(.36+2.*localPower);
    radiance+=max(0.,reflected-ambient)*.35*(1.-contact);
    contact=saturate(contact+.92*occlusion/(.68+visibility));
    return saturate(float4(radiance*(1.-.78*projected),contact));
}
)NN"
