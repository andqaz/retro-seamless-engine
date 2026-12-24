/**
 * Общая стабилизация мелкой фактуры для GLSL и HLSL.
 * Использует уже выбранные пиксели, не требует истории или новых текстур.
 */
R"CLEAN(
vec3 cleanSurface(vec3 c,vec3 a,vec3 b,vec3 d,vec3 e,vec3 result,float amountClean){
    vec3 residual=c-(a+b+d+e)*.25;
    float peak=abs(luma(residual));
    float spread=max(max(length(a-c),length(b-c)),max(length(d-c),length(e-c)));
    // Если хотя бы одна пара совпадает с центром, это может быть тонкая линия.
    float isolated=min(abs(luma(a+b-2.*c)),abs(luma(d+e-2.*c)));
    float gate=smoothstep(.004,.035,isolated)*(1.-smoothstep(.075,.21,spread));
    float impulse=gate*smoothstep(.003,.022,peak);
    // Разнонаправленные перепады внутри материала отличаем от края и тонкой линии.
    float horizontal=abs(luma(a-b)),vertical=abs(luma(d-e));
    float scatter=min(horizontal,vertical);
    float textureNoise=smoothstep(.009,.048,scatter)*(1.-smoothstep(.11,.28,spread));
    float weight=max(.64*impulse,.48*textureNoise);
    return result-clamp(residual,-.055,.055)*(weight*amountClean);
}
)CLEAN"
