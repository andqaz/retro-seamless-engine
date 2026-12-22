/**
 * Условный генератор цветовых деталей в исходном разрешении D3D11.
 * Порядок входов совпадает с train_generator.features. Применяется один раз,
 * без процедурного шума и обратной связи с уже обработанным изображением.
 */
R"RSE(
#ifdef RSE_CAPTURE
float3 generatedRGB(float2 uv,float3 c,float4 axial,float4 corners,float lod) {
    float center=luma(c);
    float2 t=scale.xy*exp2(lod);
    #define GEN_Y(u,v) luma(pyramidAt(uv+float2(u,v)*t,lod).rgb)
    if(lod>0.) {
        axial=float4(GEN_Y(-1,0),GEN_Y(1,0),GEN_Y(0,-1),GEN_Y(0,1));
        corners=float4(GEN_Y(-1,-1),GEN_Y(1,-1),GEN_Y(-1,1),GEN_Y(1,1));
    }
    float4 f0=float4(GEN_Y(-2,-2),GEN_Y(-1,-2),GEN_Y(0,-2),GEN_Y(1,-2))-center;
    float4 f1=float4(GEN_Y(2,-2),GEN_Y(-2,-1),corners.x,axial.z)-center;
    float4 f2=float4(corners.y,GEN_Y(2,-1),GEN_Y(-2,0),axial.x)-center;
    float4 f3=float4(axial.y,GEN_Y(2,0),GEN_Y(-2,1),corners.z)-center;
    float4 f4=float4(axial.w,corners.w,GEN_Y(2,1),GEN_Y(-2,2))-center;
    float4 f5=float4(GEN_Y(-1,2),GEN_Y(0,2),GEN_Y(1,2),GEN_Y(2,2))-center;

    #undef GEN_Y
    float4 energy=abs(f0)+abs(f1)+abs(f2)+abs(f3)+abs(f4)+abs(f5);
    float amplitude=dot(energy,float4(1,1,1,1))/24.;
    float gain=clamp(.125/(amplitude+.025),.7,3.5);
    float4 f6=float4(c,gain/3.5);
    f0=6*clamp(f0*gain,-.25,.25);
    f1=6*clamp(f1*gain,-.25,.25);
    f2=6*clamp(f2*gain,-.25,.25);
    f3=6*clamp(f3*gain,-.25,.25);
    f4=6*clamp(f4*gain,-.25,.25);
    f5=6*clamp(f5*gain,-.25,.25);
    energy=abs(f0)+abs(f1)+abs(f2)+abs(f3)+abs(f4)+abs(f5);
    float support=saturate(dot(energy,float4(1,1,1,1))*(14./24.))*rsqrt(gain);
)RSE"
#include "generator_weights.inc"
R"RSE(
    float3 residual=(o0.rgb-.5)*.14+(o0.a-.5)*.08;
    return support*clamp(residual,-.095,.095);
}
#endif
)RSE"
