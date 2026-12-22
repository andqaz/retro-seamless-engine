/**
 * Восстановление мелкого профиля материала из словаря сканов.
 * Выбор непрерывный и определяется окрестностью поверхности. Отсутствие
 * экранных координат в признаках предотвращает неподвижный слой зерна.
 */
R"RSE(
#ifdef RSE_CAPTURE
float materialPattern(float2 uv,float center,float4 material,float noise) {
    float2 t=scale.xy*3.;
    #define PATCH(x,y) luma(pyramidAt(uv+t*float2(x,y),.85).rgb)
    float4 u=float4(PATCH(-1,-1),PATCH(0,-1),PATCH(1,-1),PATCH(-1,0))-center;
    float4 v=float4(PATCH(1,0),PATCH(-1,1),PATCH(0,1),PATCH(1,1))-center;
    #undef PATCH
    float rms=sqrt((dot(u,u)+dot(v,v))*.125);
    float support=smoothstep(.002,.014,rms)*(1.-smoothstep(.077,.17,rms));
    float inv=1./max(.003,rms);
    u*=inv;
    v*=inv;
    float4 scores,total=0;
    float weighted=0;
)RSE"
#include "pattern_weights.inc"
R"RSE(
    float sum=dot(total,float4(1,1,1,1));
    float curve=weighted/max(.02,sum);
    float rough=.76+material.w*.55;
    float gate=1.-smoothstep(.006,.032,noise);
    return support*gate*rough*clamp(curve*min(.075,rms+.019)*3.,-.031,.031);
}
#endif
)RSE"
