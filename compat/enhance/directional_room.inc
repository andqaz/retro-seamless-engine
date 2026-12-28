/**
 * Направленное освещение по полю BSP и глубине OpenGL.
 * Получает цветные разности из выборок затенения комнаты, без отдельного
 * прохода по моделям. Радиус оценки нормали задан в единицах мира.
 */
R"DIR(
// Выбираем непрерывную сторону на границе силуэта. На плавной
// поверхности усредняем оба наклона, чтобы скрыть отдельные грани.
float roomSlope(vec2 uv,vec2 stepUV,float z,float radius){
    vec2 pair=vec2(texture2D(sceneDepth,uv-stepUV).r,texture2D(sceneDepth,uv+stepUV).r);
    vec2 slope=(pair-z)*vec2(-1,1)/radius;
    // На гребне выпуклой формы наклоны противоположны. Жёсткий выбор
    // меньшего модуля переворачивал нормаль между соседними пикселями.
    // При скачке глубины оставляем только ближнюю к центру сторону.
    vec2 magnitude=abs(slope);
    float balance=(magnitude.x-magnitude.y)/(.65+magnitude.x+magnitude.y);
    float nearSlope=mix(slope.x,slope.y,smoothstep(-.72,.72,balance));
    float jump=abs(slope.x-slope.y);
    float stable=mix(dot(slope,vec2(.5)),nearSlope,smoothstep(.38,1.25,jump));
    // Проверяем продолжение кривизны по обе стороны. Одиночный излом
    // плоскостей и разрыв глубины не должны скруглять угол стола.
    if(jump>.012 && jump<.85){
        vec2 farZ=vec2(texture2D(sceneDepth,uv-2.*stepUV).r,texture2D(sceneDepth,uv+2.*stepUV).r);
        vec2 outer=(farZ-pair)*vec2(-1,1)/radius;
        vec2 bend=(outer-slope)*vec2(-1,1)*sign(slope.y-slope.x);
        float arc=smoothstep(.005,.065,min(bend.x,bend.y))*(1.-smoothstep(.38,.82,max(bend.x,bend.y)));
        stable=mix(stable,dot(outer+slope,vec2(.25)),arc*.75);
    }
    return stable*(1.0-smoothstep(5.0,12.0,abs(nearSlope)));
}
// Для перспективы матрица переводит мировую длину в радиус на экране.
// Глубина плоскости линейна в экранных координатах до деления на w.
vec3 roomNormal(vec2 uv,float z,vec4 eye){
    vec2 proj=vec2(gl_ProjectionMatrix[0][0],gl_ProjectionMatrix[1][1]);
    vec2 span=clamp(abs(proj)*eye.w*.85,scale.xy*1.5,scale.xy*14.0);
    vec2 dz=span*abs(gl_ProjectionMatrix[3][2])*eye.w/max(abs(proj),vec2(.001));
    dz=max(dz,vec2(.00000001));
    vec2 slope=vec2(roomSlope(uv,vec2(span.x,0),z,dz.x),
                    roomSlope(uv,vec2(0,span.y),z,dz.y));
    vec3 n=vec3(slope,1.0+dot(slope,eye.xy));
    return mat3(gl_ModelViewMatrixInverse)*normalize(n);
}

// Непрозрачная стена не считается чёрным светильником. Если одна
// сторона закрыта, оцениваем перепад относительно центральной точки.
vec3 roomGradient(vec4 a,vec4 b,vec3 center){
    return (a.rgb-a.a*center)-(b.rgb-b.a*center);
}
vec3 directionalResponse(vec3 normal,mat3 gradients,vec3 raw,vec3 lit,vec3 energy){
    vec3 slope=gradients*normal;
    vec3 strength=sqrt(gradients[0]*gradients[0]+gradients[1]*gradients[1]+gradients[2]*gradients[2]);
    vec3 incidence=slope/(strength+.15);
    float y=luma(raw);
    float warm=smoothstep(.018,.095,raw.r-raw.g)*smoothstep(-.025,.055,raw.g-raw.b);
    float neutral=1.0-smoothstep(.025,.16,max(raw.r,max(raw.g,raw.b))-min(raw.r,min(raw.g,raw.b)));
    // Более широкий отклик на тёплых поверхностях. Белая ткань и яркие
    // участки сохраняют запас до насыщения каждого цветового канала.
    float wrap=warm*min(1.0,finishing.x+.6*finishing.z);
    // Тёплый рассеянный свет смягчает переход к собственной тени.
    vec3 scatter=wrap*vec3(.060,.029,.016)*energy*(1.0-y);
)DIR"
#ifdef RSE_CLASSIC_LIGHT
R"DIR(
    vec3 diffuse=incidence*(.57-.34*wrap)+.085*wrap*energy;
)DIR"
#else
R"DIR(
    // Не усиливаем шум в областях почти постоянного освещения.
    float confidence=smoothstep(.03,.22,luma(strength));
    vec3 diffuse=incidence*(.57+.23*confidence-.38*wrap)+.06*wrap*energy;
)DIR"
#endif
R"DIR(
    vec3 sheen=max(incidence,vec3(0));
    sheen*=sheen*neutral*finishing.y*smoothstep(.22,.64,y);
    vec3 response=lit*diffuse+.18*sheen+scatter;
    return (min(response,vec3(0))+max(response,vec3(0))*(1.0-lit))*
        smoothstep(.04,.28,luma(energy))*smoothstep(.015,.12,y);
}
)DIR"
