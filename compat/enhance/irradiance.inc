/**
 * Оценивает цвет рассеянного света и видимость ярких областей по пирамиде кадра.
 * NeuralPass пишет результат на четверти разрешения, генератор читает его из t8.
 * Альфа хранит долю локально перекрытого света. Геометрическая глубина не требуется.
 */
R"NN(
float4 irradiance(float2 uv,float mean) {
    float2 radius=scale.xy*clamp(.025/max(scale.x,scale.y),36.,52.);
    float3 energy=0;
    float obstruction=0;
    [unroll] for(int i=0;i<8;++i) {
        float2 axis=i==0?float2(1,0):i==1?float2(-1,0):i==2?float2(0,1):i==3?float2(0,-1):
                    i==4?float2(.707,.707):i==5?float2(-.707,.707):i==6?float2(-.707,-.707):float2(.707,-.707);
        float2 ray=radius*axis;
        float3 lamp=current.SampleLevel(smoothSampler,uv+ray,4.5).rgb;
        float3 bridge=current.SampleLevel(smoothSampler,uv+.48*ray,3.3).rgb;
        float peak=max(lamp.r,max(lamp.g,lamp.b));
        float source=smoothstep(.34,.78,peak)*smoothstep(.015,.16,peak-min(mean,.58));
        float gap=min(mean,y(lamp))-y(bridge);
        float blocked=smoothstep(.035,.18,gap);
        float weight=i<4?.16:.09;
        float3 flux=lamp*lamp*source;
        energy+=weight*flux*(1.-blocked);
        obstruction+=weight*blocked*y(flux);
    }
    return saturate(float4(energy,obstruction*3.));
}
)NN"
