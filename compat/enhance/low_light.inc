/**
 * Локальная адаптация к слабому освещению в проходе D3D11.
 * Получает исходные перепады яркости от renderGenerated, использует
 * существующую пирамиду сцены без дополнительного прохода или истории.
 */
R"RSE(
#ifdef RSE_CAPTURE
// Извлекаем детали полутонов по согласованным перепадам. Случайный
// шум, одиночные точки и обводка интерфейса не задают экспозицию.
float lowLightRelief(float l,float nearY,float mid,float4 sides,float4 corners,
                     float structure,float skin,float response) {
    float region=.18*mid+.82*nearY;
    float low=1.-smoothstep(.075,.27,region);
    float toe=smoothstep(.001,.042,l);
    float range=toe*(1.-smoothstep(.20,.48,l));
    float center=dot(sides,float4(.25,.25,.25,.25));
    float outer=dot(corners,float4(.25,.25,.25,.25));
    float continuity=smoothstep(.000002,.00028,(l-center)*(l-outer));
    float noise=abs(l-center);
    float coherent=max(structure,continuity*(1.-smoothstep(.018,.062,noise)));
    // Отдельно обрабатываем рассеянный свет и профиль маленьких деталей.
    // На границе с ярким источником не создаём тёмного ореола.
    float diff=nearY-mid;
    float support=1.-smoothstep(.055,.15,abs(diff));
    float modeling=clamp(diff,-.025,.065)*(.020+.011*skin)*support;
    float micro=clamp((l-center)*.23+response*.08,-.025,.029)*coherent;
    float lift=min(.003,.09*l);
    return range*low*clamp(lift+modeling+micro,-.09*l,.045);
}
// Не определяем кожу только по красному каналу: в тени охристые
// материалы переходят через тот же диапазон оттенков, что и лица.
// Энергия рассеянного света пропорциональна исходному цвету приёмника.
float3 lowLightBounce(float3 c,float l,float3 local,float mid,float light) {
    float chroma=max(local.r,max(local.g,local.b))-min(local.r,min(local.g,local.b));
    float neutral=1.-smoothstep(.04,.24,chroma/max(.05,luma(local)));
    float bounce=light*(1.-smoothstep(.09,.31,mid))*(1.-smoothstep(.12,.3,l));
    return c*bounce*lerp(.13,.21,neutral);
}

// Ограничиваем относительный сдвиг цвета тёмных поверхностей. Яркость
// меняется плавно, без перехода через порог отдельного класса материала.
float3 protectShadow(float3 original,float3 processed,float l,float contrast) {
    // При уже выраженной фактуре локальное усиление дробит полутень.
    // Контраст измеряем по исходным соседям, а не по результату фильтра.
    float textured=smoothstep(.055,.20,contrast);
    float3 bound=.003+original*.105;
    float3 change=processed-original;
    float3 safe=change*bound/(bound+abs(change));
        float lit=smoothstep(.12,.39,l);
    float weight=lerp(.66,1.,lit)*(1.-.58*textured*(1.-smoothstep(.26,.55,l)));
    return original+lerp(safe,change,lit)*weight;
}
#endif
)RSE"
