/**
 * Полноразмерный прогноз остатка яркости по соседям и четырём масштабам.
 * Порядок выборок соответствует train_relief.py. Убирает постоянное смещение
 * на однотонных поверхностях и ограничивает усиление у границ интерфейса.
 */
R"RSE(
#ifdef RSE_CAPTURE
float4 reliefPrediction(float4 axial,float4 diagonal,float4 bands,float center) {
    float divisor=.12+.5*(center+bands.w);
    float4 f0=4*clamp((axial-center)/divisor,-.55,.55);
    float4 f1=4*clamp((diagonal-center)/divisor,-.55,.55);
    float4 f2=4*clamp((bands-center)/divisor,-.55,.55);
)RSE"
#include "relief_weights.inc"
R"RSE(
    return saturate(o0)-.5;
}
float reliefDelta(float2 uv,float level,float4 axial,float4 bands,float gloss) {
    float2 r=scale.xy, s=r*float2(1,-1);
    float4 corners=float4(luma(sampleAt(uv+r).rgb),luma(sampleAt(uv-r).rgb),
                          luma(sampleAt(uv+s).rgb),luma(sampleAt(uv-s).rgb));
    float4 prediction=reliefPrediction(axial,corners,bands,level);
    float local=level-dot(axial+corners,float4(.125,.125,.125,.125));
    // Уменьшаем вес одиночных выбросов при шуме и на уже резких гранях.
    float energy=abs(level-bands.x)+abs(bands.x-bands.z)*.6;
    float neighbor=dot(abs(axial-level)+abs(corners-level),float4(.125,.125,.125,.125));
    float noise=smoothstep(.44,.96,abs(local)/(.009+neighbor));
    float trust=smoothstep(.0015,.017,energy)*(1-smoothstep(.035,.125,abs(local)));
    trust*=1-.68*noise;
    float signal=prediction.x*.26+prediction.y*.16+prediction.z*.08;
    signal+=max(0.,prediction.w)*gloss*.20;
    float limit=min(.064,.34*level+.005);
    return trust*clamp(signal,-limit,limit);
}
// Непрерывная кривая с неподвижной точкой чёрного. Широкий фон влияет
// только на силу коррекции, поэтому движение камеры не меняет экспозицию
// всего кадра при появлении отдельной лампы.
float3 liftShadows(float3 rgb,float wide,float light,float localMean,float level) {
    float y=max(0.,.64*luma(rgb)+.36*localMean);
    float shade=1-smoothstep(.035,.34,wide);
    float rolloff=1/(1+6*y);
    float lift=light*(.48+1.32*shade)*y*rolloff*rolloff*(1-smoothstep(.28,.68,y));
    float3 lit=rgb+lift*lerp(float3(1,1,1),clamp(rgb/max(.012,y),.14,1.9),.74);
    // Уменьшаем засветку на светлых сценах и разделяем полутона. Граница
    // чёрного фиксирована, а цветная составляющая ослабляется лишь у белого.
    float key=smoothstep(.15,.62,wide);
    float mapped=saturate(luma(lit));
    float contrast=key*.62*light*(mapped-.58)*mapped*(1-mapped);
    float peak=max(lit.r,max(lit.g,lit.b));
    float shoulder=max(0.,peak-.83);
    float preserve=1-smoothstep(.76,1.,level);
    lit*=1-preserve*light*shoulder*shoulder/(.34+shoulder)/max(.83,peak);
    return lerp(rgb,lit+contrast,smoothstep(.0,.028,level));
}
#endif
)RSE"
