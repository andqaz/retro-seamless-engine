/**
 * Локальное покрытие ступенек на силуэтах OpenGL.
 * Сравнивает глубину на соседних пикселях. Не изменяет прямые линии,
 * однопиксельные штрихи и детали внутри плоской текстуры.
 */
R"EDGE(
#ifdef RSE_LIGHT_MAP
// В углу ступеньки один сосед по каждой оси лежит на другой поверхности.
// Коэффициент покрытия ограничен четвертью пикселя с каждой стороны.
vec4 silhouetteCoverage(vec2 uv,vec2 x,vec2 y,vec3 a,vec3 b,vec3 d,vec3 e,out float edge){
    float center=texture2D(sceneDepth,uv).r;
    vec4 z4=vec4(texture2D(sceneDepth,uv-x).r,texture2D(sceneDepth,uv+x).r,
                 texture2D(sceneDepth,uv-y).r,texture2D(sceneDepth,uv+y).r);
    vec4 gap=(z4-center)/max(.0001,1.0-center);
    vec4 cut=smoothstep(.012,.060,abs(gap));
    edge=max(max(cut.x,cut.y),max(cut.z,cut.w));
    vec2 corner=abs(cut.xz-cut.yw);
    float coverage=corner.x*corner.y;
    float signMatch=(gap.x+gap.y)*(gap.z+gap.w);
    if(signMatch<=0.0)coverage=0.0;
    vec3 across=mix(a,b,step(cut.x,cut.y))+mix(d,e,step(cut.z,cut.w));
    return vec4(.5*across*coverage,coverage);
}
#endif
)EDGE"
