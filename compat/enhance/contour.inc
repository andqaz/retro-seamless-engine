/**
 * Коррекция силуэта и средних масштабов SDR для D3D11 и OpenGL.
 * Использует соседние выборки ядра, не требует масок лица или истории.
 * Мягкие градиенты кожи и ткани обрабатываются отдельно от мелкого шума.
 */
R"RSE(
#ifdef RSE_RECONSTRUCTION
// Для диагональной ступеньки выбираем касательную с наименьшей разностью.
// Одинокие штрихи, прямые линии и пересечения сохраняются.
vec3 contourDelta(vec3 c,vec3 ul,vec3 ur,vec3 dl,vec3 dr,vec4 crossY,vec4 cornerY) {
    float mainDiff=abs(cornerY.x-cornerY.w);
    float otherDiff=abs(cornerY.y-cornerY.z);
    vec3 tangent=mainDiff<otherDiff?0.5*(ul+dr):0.5*(ur+dl);
    float along=min(mainDiff,otherDiff);
    float across=max(mainDiff,otherDiff);
    float slant=min(abs(crossY.x-crossY.y),abs(crossY.z-crossY.w));
    float confidence=smoothstep(0.025,0.14,slant)*(1.0-smoothstep(0.14,0.58,along/(across+0.001)));
    return clamp(tangent-c,-0.12,0.12)*confidence;
}

// Восстанавливаем полутон по близким по цвету соседям, не перенося
// яркость фона на лицо. Порог относительный для тёмных и светлых областей.
float formDetail(float level,float localMean,vec4 ring,float grain) {
    vec4 diff=localMean-ring;
    vec4 trust=1.0-smoothstep(0.045,0.18,abs(diff));
    float relief=dot(diff,trust)/(1.5+dot(trust,vec4(1.0,1.0,1.0,1.0)));
    return clamp(relief,-0.042,0.042)*smoothstep(0.025,0.14,level)*
        (1.0-smoothstep(0.68,0.95,level))*(1.0-grain);
}

// Мягкое ограничение положительной поправки сохраняет оттенок бликов.
// Если канал уже насыщен, не накапливаем дополнительный пересвет.
vec3 preserveHighlights(vec3 c,vec3 result) {
    vec3 delta=result-c;
    vec3 lift=max(delta,0.0);
    vec3 room=max(1.0-c,0.0);
    vec3 shoulder=lift*smoothstep(0.54,0.88,max(c,result));
    return result-shoulder+shoulder*room/(room+shoulder+0.00001);
}
#endif
)RSE"
