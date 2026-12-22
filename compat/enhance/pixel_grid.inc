/**
 * Восстанавливает контуры внутри уже удвоенной пиксельной сетки.
 * Общий код WGC и OpenGL проверяет блок и соседей до изменения цвета.
 * Координаты интерфейса и разрешение вывода остаются исходными.
 */
R"RSE(
#ifdef RSE_RECONSTRUCTION
float gridDiff(vec3 a,vec3 b) {
    vec3 v=abs(a-b);
    return max(max(v.r,v.g),v.b);
}
vec3 gridCorner(vec2 uv,vec2 pitch,vec3 center) {
    vec2 pixel=floor(uv/pitch);
    vec2 quadrant=2.0*(pixel-2.0*floor(0.5*pixel))-1.0;
    vec2 x=vec2(quadrant.x*pitch.x,0.0);
    vec2 y=vec2(0.0,quadrant.y*pitch.y);
    // Нативные штрихи текста внутри ячейки должны остаться нетронутыми.
    float spread=max(gridDiff(center,sampleAt(uv-x).rgb),gridDiff(center,sampleAt(uv-y).rgb));
    spread=max(spread,gridDiff(center,sampleAt(uv-x-y).rgb));
    if(spread>0.012) return center;
    vec3 side=sampleAt(uv+x).rgb;
    vec3 cap=sampleAt(uv+y).rgb;
    float difference=min(gridDiff(side,center),gridDiff(cap,center));
    if(difference<0.035) return center;
    float error=max(gridDiff(side,cap),max(gridDiff(side,sampleAt(uv+x-y).rgb),
                                           gridDiff(cap,sampleAt(uv+y-x).rgb)));
    // Противоположные стороны отсеивают отдельные точки и прямые линии.
    float support=min(gridDiff(side,sampleAt(uv-2.0*x).rgb),gridDiff(cap,sampleAt(uv-2.0*y).rgb));
    float confidence=(1.0-smoothstep(0.04,0.32,error/difference))*smoothstep(0.25,0.85,support/difference);
    return mix(center,0.5*(side+cap),0.46*confidence);
}
#endif
)RSE"
