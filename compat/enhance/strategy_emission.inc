/**
 * Оценка локального свечения по пирамиде текущего кадра стратегий.
 * Фильтр RSE вызывает этот проход один раз на блок 4 × 4 пикселя.
 */
R"(
Texture2D image : register(t0);
SamplerState diffuseSampler : register(s1);
cbuffer Settings { float4 scale; float4 amount; float4 finishing; float4 options; }
#define pyramidAt(p,l) image.SampleLevel(diffuseSampler,p,l)
float luma(float3 c){return dot(c,float3(.299,.587,.114));}
// Вектор освещённости земли указывает направление видимого пятна фары.
float ground(float2 p){return luma(pyramidAt(p,2.8).rgb);}
// У меню SAGE вертикальный край кнопок синий либо золотой.
// Проверяем три точки, чтобы не закрывать правую часть обычной игровой сцены.
bool sageEdge(float y){
    float3 c=pyramidAt(float2(.651,y),0).rgb;
    return abs(c.b-c.r)>.42 && c.g>.10;
}
float4 main(float4 pos:SV_Position):SV_Target {
    float2 p=pos.xy/ceil(.25/scale.xy);
    if(options.w>2.5 && p.x>.63 && p.y<.61 &&
       sageEdge(.225) && sageEdge(.365) && sageEdge(.475))return float4(0,0,-1,0);
    if(p.y<.045 || (options.w>2.5?(p.y>.75 || (p.y<.19 && p.x>.63)):p.x>.735))return 0;
    float3 core=pyramidAt(p,1.15).rgb;
    float peak=max(core.r,max(core.g,core.b));
    if(peak<.69)return 0;
    float3 ring=pyramidAt(p,2.4).rgb;
    float3 field=pyramidAt(p,4).rgb;
    float contrast=smoothstep(.095,.31,luma(core-field));
    float heat=smoothstep(.12,.39,max(ring.r-ring.b,field.r-field.b));
    float fire=heat*smoothstep(.81,.99,core.r)*smoothstep(.46,.82,core.g);
    // Засвеченный центр взрыва остаётся источником даже в светлом окружении.
    float flash=heat*smoothstep(.45,.74,ring.g)*smoothstep(.80,.99,core.g)*smoothstep(.45,.88,core.b);
    contrast=max(contrast,flash);
    float lamp=smoothstep(.71,.96,luma(core))*smoothstep(.07,.25,luma(core-ring));
    // Жёлтые и зелёные ячейки строительства имеют узкий синий диапазон.
    float grid=options.w<2.5?smoothstep(.60,.76,core.g)*(1-smoothstep(.31,.40,core.b)):0;
    float intensity=(max(fire,lamp)*contrast+flash*3.0)*(1-grid);
    if(intensity<.015)return 0;
    float2 r=scale.xy*clamp(.011/scale.y,7.,19.);
    float2 axis=float2(ground(p+float2(r.x,0))-ground(p-float2(r.x,0)),
                       ground(p+float2(0,r.y))-ground(p-float2(0,r.y)));
    float beam=(1-heat)*smoothstep(.055,.23,length(axis));
    // RG хранит взвешенное направление, B — мощность, A — долю пламени.
    return intensity*float4(axis*beam/max(.001,length(axis)),1,heat);
}
)"
