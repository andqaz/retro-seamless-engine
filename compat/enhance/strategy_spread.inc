/**
 * Распределяет свет видимых источников на уменьшенном буфере Direct3D.
 * Направление фар оценивает по пятну света. Огонь освещает во все стороны.
 */
R"(
Texture2D sources : register(t11);
SamplerState linearClamp : register(s1);
cbuffer Settings { float4 scale; float4 amount; float4 finishing; float4 options; }
float3 contribution(float2 p,float2 dir,float distance,float lod){
    float4 s=sources.SampleLevel(linearClamp,p,lod);
    if(s.b<.0005)return 0;
    float strength=length(s.rg);
    float beam=saturate(strength/s.b);
    float cone=smoothstep(.68,.98,dot(dir,s.rg)/max(strength,.0001));
    float fire=saturate(s.a/s.b);
    float diffuse=exp2(-distance*lerp(3.0,1.45,fire));
    float spot=cone*2.8*exp2(-distance*1.05);
    return s.b*lerp(diffuse,spot,beam)*lerp(float3(.82,.93,1),float3(1,.49,.115),fire);
}
float4 main(float4 pos:SV_Position):SV_Target {
    float2 stepUV=1/ceil(.25/scale.xy);
    float2 uv=pos.xy*stepUV;
    float4 center=sources.SampleLevel(linearClamp,uv,0);
    if(center.b<0)return 0;
    float3 sum=.18*float3(center.b,.92*center.b-.44*center.a,center.b-.88*center.a);
    [unroll] for(int i=0;i<8;i++){
        float a=.78539816*i;
        float2 dir=float2(cos(a),sin(a));
        sum+=.16*contribution(uv-dir*stepUV,dir,.24,0);
        sum+=.14*contribution(uv-dir*stepUV*2.5,dir,.50,1.1);
        sum+=.18*contribution(uv-dir*stepUV*5,dir,.78,2.2);
        sum+=.23*contribution(uv-dir*stepUV*10,dir,1.1,3.3);
        sum+=.24*contribution(uv-dir*stepUV*18,dir,1.7,4.);
    }
    return float4(sum,1);
}
)"
