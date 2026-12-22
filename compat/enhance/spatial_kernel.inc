/**
 * Свёртки SpatialPass. На половинном разрешении храним четыре фазы
 * исходной яркости, после декодирования выбираем фазу в generative_frame.
 * Сетка признаков ограничена краем изображения, веса поступают из b1.
 */
R"CNN(
Texture2D inputA : register(t6);
Texture2D inputB : register(t7);
Texture2D original : register(t0);
cbuffer Model : register(b1) {float4 w[293];}
struct Features {float4 a:SV_Target0;float4 b:SV_Target1;};
float y(int2 p) {
    return dot(original.Load(int3(p,0)).rgb,float3(.299,.587,.114));
}
#if STAGE == 2
float4 main(float4 pos:SV_Position):SV_Target {
#else
Features main(float4 pos:SV_Position) {
#endif
    uint width,height;
    original.GetDimensions(width,height);
    int2 last=int2(width,height)-1;
#if STAGE == 0
    float4 a=w[72],b=w[73];
#elif STAGE == 1
    float4 a=w[218],b=w[219];
#else
    float4 a=w[292];
#endif
    [unroll] for(int k=0;k<9;++k) {
        int2 d=int2(k%3,k/3)-1;
        int2 p=clamp(int2(pos.xy)+d*(STAGE==1?2:1),0,last/2);
#if STAGE == 0
        p*=2;
        int2 end=min(p+1,last);
        float4 u=float4(y(p),y(int2(end.x,p.y)),y(int2(p.x,end.y)),y(end));
        [unroll] for(int j=0;j<4;++j) {
            a+=u[j]*w[k*8+j*2];
            b+=u[j]*w[k*8+j*2+1];
        }
#else
        float4 u=inputA.Load(int3(p,0)),v=inputB.Load(int3(p,0));
        [unroll] for(int j=0;j<4;++j) {
#if STAGE == 1
            int n=74+k*16+j*2;
            a+=u[j]*w[n]+v[j]*w[n+8];
            b+=u[j]*w[n+1]+v[j]*w[n+9];
#else
            int n=220+k*8+j;
            a+=u[j]*w[n]+v[j]*w[n+4];
#endif
        }
#endif
    }
#if STAGE == 2
    return a/16.;
#else
    Features f;
    f.a=max(a,.1*a);
    f.b=max(b,.1*b);
    return f;
#endif
}
)CNN"
