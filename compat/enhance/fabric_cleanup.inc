/**
 * Подавляет пятна палитры при создании кеша OpenGL 2× и 4×.
 * Работает в координатах исходной карты до построения новых mip-уровней.
 * Не использует экранные координаты, глубину или освещение сцены.
 */
R"FABRIC(
uniform int cleanFabric;
// На светлой нейтральной ткани сохраняем швы, на тёмных поверхностях
// отделяем разброс соседних цветов от направленного перепада яркости.
vec3 filterFabric(vec2 uv,vec2 texel,vec3 reconstructed,bool atlas){
    vec3 avg=vec3(0.);
    vec2 gradient=vec2(0.);
    float square=0.;
    float alongX=0.,alongY=0.,last=0.;
    float previousRow[5];
    const vec3 lumaWeights=vec3(.299,.587,.114);
    for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++){
        vec2 offset=vec2(i,j);
        vec2 coord=uv+offset*texel;
        if(atlas)coord=clamp(coord,.5*texel,1.-.5*texel);
        vec4 sampleColor=textureLod(sourceMap,coord,0.);
        if(sampleColor.a<.999)return reconstructed;
        float y0=dot(sampleColor.rgb,lumaWeights);
        if(i> -2)alongX+=abs(y0-last);
        if(j> -2)alongY+=abs(y0-previousRow[i+2]);
        previousRow[i+2]=y0;
        last=y0;
        avg+=sampleColor.rgb*.04;
        gradient+=offset*y0*.04;
        square+=y0*y0*.04;
    }
    float level=dot(avg,lumaWeights);
    float deviation=sqrt(max(0.,square-level*level));
    float edge=length(gradient)/(.005+deviation);
    // Порог зависит от дисперсии исходника, а не от цвета или типа модели.
    float ink=abs(dot(reconstructed-avg,lumaWeights));
    float mask=(1.-smoothstep(.065,.145,deviation))*(1.-smoothstep(.085,.185,ink));
    mask*=1.-smoothstep(.52,1.10,edge);
    float chroma=length((reconstructed-avg)-dot(reconstructed-avg,lumaWeights));
    mask*=1.-smoothstep(.10,.22,chroma);
    // Штрихи решёток могут иметь нулевой средний градиент, но сохраняют
    // преимущественное направление даже при чередовании тёмных полос.
    float stripe=abs(alongX-alongY)/(.01+alongX+alongY);
    mask*=1.-smoothstep(.22,.56,stripe);
    // Для случайных выбросов усиливаем очистку только внутри однородной области.
    float peak=smoothstep(1.1,2.3,ink/(.004+deviation));
    float amount=mix(.77,.58,smoothstep(.27,.59,level));
    amount=mix(amount,.93,peak);
    mask*=1.-.55*smoothstep(.33,.66,edge);
    return mix(reconstructed,avg,amount*mask);
}
)FABRIC"
