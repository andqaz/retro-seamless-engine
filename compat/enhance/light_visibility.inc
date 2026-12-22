/**
 * Фильтрация карты в координатах света. Общий порог глубины исключает
 * скачки яркости по диагоналям полигонов. Ограничение области исключает повтор тени за краем карты.
 */
R"MAP(
uniform sampler2DShadow lightMap;

// Широкая секущая усредняет уклон через несколько полигонов.
// Перед границей силуэта выбираем сторону с меньшим скачком глубины.
vec3 receiverTangent(vec2 uv,vec2 delta,float z,vec3 p) {
    float a=texture2D(sceneDepth,uv-delta).r;
    float b=texture2D(sceneDepth,uv+delta).r;
    vec3 left=p-lightPosition(uv-delta,a);
    vec3 right=lightPosition(uv+delta,b)-p;
    float threshold=.06*max(1.0-z,.0001);
    float weight=smoothstep(-threshold,threshold,abs(a-z)-abs(b-z));
    return mix(left,right,weight);
}
// Нормаль из касательных уже в пространстве света. Учитываем различие
// продольного и поперечного масштаба карты при расчёте рассеянного света.
vec3 shadeReceiver(vec2 uv,float z,vec3 rgb,float light) {
    vec3 p=lightPosition(uv,z);
    float bound=max(max(abs(p.x-.5),abs(p.y-.5)),abs(p.z-.5));
    if(bound>.49 || z>=.99999)return rgb;
    float fade=1.0-smoothstep(.33,.49,bound);
    vec2 stepUV=scale.xy*clamp(1.55+85.0*(1.0-z),2.0,14.0);
    vec3 dx=receiverTangent(uv,vec2(stepUV.x,0.0),z,p);
    vec3 dy=receiverTangent(uv,vec2(0.0,stepUV.y),z,p);
    vec3 n=cross(dx,dy);
    float facing=abs(n.z)/max(length(n),1e-12);
    fade*=smoothstep(.13,.69,facing);
    // На малой дистанции одна ячейка карты может закрыть несколько
    // мелких деталей. Снижаем вклад карты до уровня контактного света.
    // Глубина камеры меняется при повороте даже у неподвижной точки.
    // Привязываем ослабление к расстоянию, а не к проекции на ось взгляда.
    vec3 ray=vec3((2.0*uv-1.0)/vec2(gl_ProjectionMatrix[0].x,gl_ProjectionMatrix[1].y),1.0);
    float proximity=(1.0-z)*inversesqrt(dot(ray,ray));
    fade*=1.0-.86*smoothstep(.034,.082,proximity);
    // Сравниваем глубину в точке каждой выборки, а не в центре фильтра.
    // На наклонной стене соседние тексели имеют разную ожидаемую глубину.
    vec2 slope=-n.xy*(sign(n.z)/max(abs(n.z),max(length(n)*.14,1e-12)));
    p.z-=.0038+.0036*length(slope);
    // Два среза видимости вдоль луча различают близкий контакт и удалённую
    // преграду без второго буфера глубины. Радиус меняется плавно благодаря
    // аппаратной фильтрации сравнений. Оси ядра закреплены в карте света.
    float nearHit=1.0-texture(lightMap,p-vec3(0,0,.012));
    float farHit=1.0-texture(lightMap,p-vec3(0,0,.052));
    float radius=(1.05+.90*nearHit+1.35*farHit)/float(textureSize(lightMap,0).x);
    float visible=2.0*texture(lightMap,p);
    vec2 axis=vec2(radius,0.0);
    for(int i=0;i<4;i++){
        vec2 inner=axis*.52;
        vec2 outer=axis*.82+vec2(-axis.y,axis.x)*.58;
        visible+=1.5*texture(lightMap,p+vec3(inner,dot(slope,inner)));
        visible+=texture(lightMap,p+vec3(outer,dot(slope,outer)));
        axis=vec2(-axis.y,axis.x);
    }
    float visibility=visible/12.0;
    vec3 metric=n*vec3(1.0,1.0,.75);
    float cosine=metric.z/max(length(metric),1e-12);
    float diffuse=clamp(cosine-.48,-.48,.52);
    float weight=fade*min(1.0,light*2.78);
    float luminance=clamp(luma(rgb),0.0,1.0);
    // Сохраняем запечённое затенение и часть рассеянного света в тени.
    float blocked=(1.0-visibility)*mix(.13,.29,smoothstep(.04,.34,luminance));
    float key=diffuse*visibility*(1.0-luminance)*.32;
    return rgb*(1.0+weight*(key-blocked));
}
)MAP"
