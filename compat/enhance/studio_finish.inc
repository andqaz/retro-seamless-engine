/**
 * Завершение кадра Studio до вывода HUD. Использует соседей из основного
 * прохода и сохраняет вклад освещения при очистке исходной фактуры.
 */
R"STUDIO(
vec3 studioFinish(vec3 c,vec3 a,vec3 b,vec3 d,vec3 e,vec3 lit,float aa,float span){
    vec3 mean=(a+b+d+e)*.25;
    vec3 residual=c-mean;
    float across=abs(luma(a-b)),along=abs(luma(d-e));
    float corner=min(across,along)/(max(across,along)+.001);
    // У ступеньки есть перепад по обеим осям. Прямые штрихи оставляем.
    float edge=smoothstep(.10,.32,span)*smoothstep(.24,.88,corner);
    float isolated=min(abs(luma(a+b-2.*c)),abs(luma(d+e-2.*c)));
    float noise=smoothstep(.003,.026,isolated)*(1.-smoothstep(.058,.16,span));
    // Оставляем часть высоких частот и ограничиваем коррекцию без ореола.
    vec3 cleaned=lit-clamp(residual,-.04,.04)*noise*.74;
    return cleaned-residual*(edge*min(.45,aa*.7));
}
)STUDIO"
