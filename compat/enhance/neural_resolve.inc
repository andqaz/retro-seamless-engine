/**
 * Смешивание с исходным SDR-кадром. Ограничивает поправку видимой
 * структурой, подавляет ореолы, не переносит силуэт через границу объекта.
 */
R"RSE(
#ifdef RSE_CAPTURE
Texture2D materialMap : register(t2);
Texture2D flowMap : register(t3);
Texture2D sceneMap : register(t4);
vec3 neuralFinish(vec2 uv,vec3 c,vec3 rgb,vec3 lo,vec3 hi,float contrast,
                  float light,vec4 controls,float edgeBlend,float4 axial) {
    float4 response=materialMap.SampleLevel(diffuseSampler,uv,0);
    float4 flow=flowMap.SampleLevel(diffuseSampler,uv,0);
    float level=luma(c);
    float4 bands=float4(luma(pyramidAt(uv,1).rgb),luma(pyramidAt(uv,2).rgb),
                        luma(pyramidAt(uv,3).rgb),luma(pyramidAt(uv,4).rgb));
    float fine=lerp(bands.x,bands.y,.5);
    float mid=lerp(bands.z,bands.w,.3);
    float3 surroundings=pyramidAt(uv,5.5).rgb;
    float wide=luma(surroundings);
    float4 scene=sceneMap.SampleLevel(diffuseSampler,uv,0);
    float grain=level-fine;
    float slope=fine-mid;
    float area=mid-wide;
    float structure=smoothstep(.004,.055,abs(grain)+abs(slope)+abs(area)*.55);
    float safe=(1-smoothstep(.14,.4,contrast))*(1-smoothstep(.06,.21,abs(grain)));
    safe*=smoothstep(.015,.105,level)*(1-smoothstep(.77,.99,level));
    // Рельеф влияет на уже существующий перепад света. Для однотонной
    // области и на границе с ярким фоном не создаём ложную тень.
    float relief=response.y;
    // Нейтральный уровень смещён к медиане затемнённых сцен.
    float diffuse=(response.x-.46)*.18*structure;
    float shape=clamp(slope,-.095,.095)*(.34+.40*relief);
    float occlusion=min(0.,area)*.22*(.5+relief);
    float sheen=response.z*smoothstep(.012,.15,slope+.4*area)*.09;
    float lightGain=min(1.,light*1.6+controls.z*.57);
    float correction=clamp(diffuse+shape+max(0.,area)*.13+occlusion+sheen,-.082,.089);
    float bandwidth=1-smoothstep(.05,.17,abs(grain));
    float textureGain=min(1.,controls.x*5);
    float micro=(grain*response.w*.29+clamp(flow.w-.5,-.18,.18)*.045*structure)*bandwidth;
    micro+=reliefDelta(uv,level,axial,bands,response.z);
    float fade=1-smoothstep(.08,.24,abs(slope)+abs(area)*.4);
    rgb+=safe*(textureGain*micro+lightGain*correction*fade)*clamp(c/max(.12,level),.62,1.38);
    // Световой отклик действует на всё изображение. Сдерживаем цветные
    // ореолы на границах и не теряем детали в тёмных участках.
    float3 tint=(scene.rgb-.5)*.26;
    float netY=luma(tint);
    float rangeGuard=1-smoothstep(.045,.18,abs(grain)+abs(slope)*.32);
    float limit=min(.065,level*.13);
    float tone=clamp(netY,-limit,.073);
    // Цветовой отклик на нейтральной поверхности требует наблюдаемого
    // источника. Убираем цветовой сдвиг самой сети при сером окружении.
    float chroma=smoothstep(.002,.065,length(c-level)+length(surroundings-wide));
    float3 bounce=clamp(tint-netY,-.028,.028)*chroma;
    // Проекция в полном разрешении учитывает исходные границы, чтобы
    // затенение от соседней стены не переходило на яркий силуэт.
    float continuity=1-smoothstep(.045,.19,abs(grain)+.45*abs(slope));
    float ambient=smoothstep(.08,.52,wide);
    float receiver=smoothstep(.055,.25,level)*(1-smoothstep(.74,.98,level));
    float contact=smoothstep(.045,.59,scene.w)*continuity*receiver;
    float shade=contact*min(.18,.28*level)*controls.z*(.5+.64*ambient);
    rgb+=safe*rangeGuard*lightGain*(.62+.28*ambient)*(tone+bounce);
    rgb-=shade*lerp(1.+chroma*float3(.03,0.,-.09),clamp(c/max(.08,level),.62,1.35),.52);
    // На яркой земле цветные фрагменты легко сливаются в белый.
    // Сохраняем блики, снижая усиление мелкой фактуры в рассеянном свете.
    float bright=ambient*lightGain*smoothstep(.36,.8,level);
    rgb=lerp(rgb,c,.32*bright);
    rgb-=bright*.075*saturate(rgb)*(1-smoothstep(.76,.99,level));
    // Сглаживаем диагонали только в пределах текущей цветовой окрестности.
    rgb+=edgeBlend*controls.w*safe*.28*(clamp(pyramidAt(uv,1).rgb,lo,hi)-c);
    if(options.x==2 && flow.z>.05) {
        float2 offset=round(flow.xy*64-32);
        float3 prev=historyAt(uv+offset*scale.xy).rgb;
        float3 delta=abs(prev-c);
        float trust=flow.z*(1-smoothstep(.008,.055,max(delta.r,max(delta.g,delta.b))));
        rgb+=(clamp(prev,lo,hi)-c)*(.32*trust*safe);
    }
    return liftShadows(rgb,wide,lightGain,fine,level);
}
#endif
)RSE"
