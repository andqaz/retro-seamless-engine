/**
 * Пространственная светотень RSE Runtime Renderer. Использует пирамиду яркости
 * исходного кадра для разделения фактуры, формы и рассеянного света.
 * Не требует данных конкретной игры. Не подменяет расчёт видимости по глубине.
 */
R"RSE(
#ifdef RSE_PYRAMID
vec3 environmentLight(vec2 uv,vec3 base,vec3 rgb,float edge,float grain,
                        float light,vec3 controls,vec3 incident,vec3 chroma) {
    // Ширина зон задаётся относительно высоты кадра. Дробные уровни
    // интерполируются аппаратно, чтобы масштаб не прыгал при смене режима.
    float lod=options.y;
    vec3 fine=pyramidAt(uv,lod).rgb;
    vec3 mid=pyramidAt(uv,lod+2.0).rgb;
    vec3 wide=pyramidAt(uv,lod+3.5).rgb;
    vec3 room=pyramidAt(uv,lod+5.0).rgb;
    float y=luma(base), f=luma(fine), m=luma(mid), w=luma(wide), r=luma(room);
    float wideLuma=w;
#ifdef RSE_LIGHT_MAP
    // Широкие уровни пирамиды смешивают освещение несвязанных поверхностей.
    // При наличии мирового поля ограничиваем перенос яркости локальным тоном.
    if(anchoredLight!=0){
        float anchor=mix(y,f,1.0-smoothstep(.024,.095,abs(y-f)));
        m=anchor+clamp(m-anchor,-.020,.020);
        w=m+clamp(w-m,-.017,.017);
        r=w+clamp(r-w,-.016,.016);
    }
#endif
    float guard=smoothstep(0.018,0.105,y)*(1.0-smoothstep(0.72,0.99,y));
    guard*=1.0-smoothstep(0.16,0.45,edge);
    // Крупные перепады через силуэты не должны создавать светлую кайму.
    float samePlane=1.0-smoothstep(0.085,0.29,abs(f-m)+abs(m-w)*0.5);
    // По уклону яркости в малой окрестности оцениваем рельеф, а по
    // широкой — откуда уже падает свет. На плоском цвете отклик равен нулю.
    vec2 texel=scale.xy*exp2(lod);
    vec2 dx=vec2(texel.x,0.0), dy=vec2(0.0,texel.y);
#ifdef RSE_DEPTH9
    // В ps_3_0 оставляем в регистрах только яркость четырёх соседей.
    vec4 localY=vec4(luma(pyramidAt(uv+dx,lod).rgb),luma(pyramidAt(uv-dx,lod).rgb),
                      luma(pyramidAt(uv+dy,lod).rgb),luma(pyramidAt(uv-dy,lod).rgb));
#else
    vec3 east=pyramidAt(uv+dx,lod).rgb,west=pyramidAt(uv-dx,lod).rgb;
    vec3 north=pyramidAt(uv+dy,lod).rgb,south=pyramidAt(uv-dy,lod).rgb;
    vec4 localY=vec4(luma(east),luma(west),luma(north),luma(south));
#endif
    vec2 slope=localY.xz-localY.yw;
#ifndef RSE_DEPTH9
    vec4 cleanup=textureCleanup(base,fine,mid,.25*(east+west+north+south),
        localY,edge,min(1.0,controls.x+controls.z+.32*light));
    rgb-=cleanup.rgb;
    float suppression=.38*cleanup.a;
#else
    float suppression=0.0;
#endif
    // Выбираем соседей со сходной яркостью на текущем уровне пирамиды.
    // Так светлая стена за плечом не превращается в подсветку его контура.
    vec4 gap=localY-y;
    vec4 affinity=1.0-smoothstep(.038,.16,abs(gap));
    float support=dot(affinity,vec4(.25,.25,.25,.25));
    float continuity=smoothstep(.28,.91,support)*(1.0-smoothstep(.035,.16,abs(y-f)));
    samePlane*=continuity;
    float reliefBand=-dot(gap,affinity)/(1.0+4.0*support);
    float relief=dot(slope,incident.xy)*incident.z;
    float textured=smoothstep(0.002,0.026,abs(y-f)+length(slope));
    float material=clamp((y-f)*0.42+(f-m)*0.62+0.22*relief,-0.047,0.047)*textured;
    material*=controls.x*(1.0-grain)*samePlane*(1.0-suppression);
    // Соседние уровни не должны дважды подчёркивать тёмный шов.
    // Снижаем вклад мелких деталей в полутени, оставляя крупный градиент.
    float penumbra=1.0-smoothstep(0.08,0.34,m);
    float modelling=clamp(0.64*(m-w)+0.50*(w-r),-0.085,0.085);
    float recess=smoothstep(0.006,0.085,m-f)*smoothstep(0.004,0.085,w-f);
    float shadow=min(0.12*y,0.037)*recess*samePlane*(1.0-0.5*penumbra);
    float soft=smoothstep(0.003,0.060,abs(m-w)+abs(w-r));
    float form=controls.z*(modelling*samePlane*soft-shadow);
    // Форма малых деталей между фактурой и крупным освещением. На
    // линейном градиенте парные вклады сокращаются, зерно не усиливается.
    float contour=clamp(reliefBand,-.055,.055)*(1.0-grain)*continuity;
    // На тёплых матовых поверхностях яркость пор и зерна не должна
    // определять форму. Оцениваем цвет по сглаженной основе, чтобы
    // соседние пиксели одной поверхности получали одинаковый отклик.
    float matte=smoothstep(.012,.085,fine.r-fine.b)*(1.0-smoothstep(.20,.43,fine.r-fine.b))
                *(1.0-smoothstep(.05,.19,length(slope)));
    float freckle=clamp(y-f,-.064,.064)*matte*continuity;
    contour*=1.0-suppression;
    form-=controls.z*(.63*freckle*(1.0-suppression)+.35*matte*contour);
    form+=controls.z*contour*mix(.44,.92,smoothstep(.06,.32,y));
    // Для плавных бликов и затемнений оцениваем форму освещённого объёма
    // по локальному отношению двух полос. Ослабляем контакт на ярких контурах.
    float separation=clamp((f-m)/(0.18+f+m),-0.15,0.15);
    form+=controls.z*soft*samePlane*separation*min(y,0.38)*0.80;
    // Повышаем различимость полутонов внутри освещённых участков,
    // ограничивая изменение как в тёмных помещениях, так и на белых поверхностях.
    // Отделяем адаптацию глаза в тёмной комнате от света на поверхности.
    // Нулевой сигнал остаётся чёрным. Светлая стена за тёмным силуэтом
    // не должна менять его экспозицию, поэтому доверяем только близким уровням.
    float ambient=mix(m,0.58*w+0.42*r,samePlane);
    float darkRoom=1.0-smoothstep(0.10,0.46,ambient);
    float toe=y/(0.11+y)*(1.0-smoothstep(0.12,0.52,y));
    float exposure=light*(0.14*y*(1.0-y)+0.17*darkRoom*toe);
    // Свет от окружения оцениваем на двух широких уровнях. На границе
    // объектов разрешаем только нейтральное заполнение без переноса оттенка.
    float surroundLight=smoothstep(0.045,0.38,0.65*w+0.35*r);
    float fill=light*penumbra*(0.14+0.18*surroundLight*samePlane)*toe;
    fill*=smoothstep(0.014,0.075,y)*(1.0-smoothstep(0.09,0.32,edge));
    // Широкое пятно освещения определяется по соседним масштабам,
    // а рельеф получает свет со стороны уже существующего источника.
    float lit=smoothstep(0.12,0.68,ambient);
    float zone=(lit-0.46)*y*(1.0-y);
    float facing=clamp(relief,-0.08,0.08)*textured*(1.0-grain);
    form+=controls.z*samePlane*(0.48*zone+0.33*facing);
    // В затенённых нишах сохраняем рассеянный свет и читаемость материала.
    form=max(form,-0.32*y);
    form*=1.0-penumbra*0.55;
    vec3 tint=clamp(base/max(y,0.085),0.48,1.55);
    vec3 reflected=(wide-wideLuma)*controls.z*0.19*samePlane*smoothstep(0.08,0.4,w);
    vec3 radiance=max(mid-0.55,vec3(0.0,0.0,0.0))*smoothstep(0.42,0.88,m);
    vec3 bloom=controls.y*radiance*(1.0-rgb)*0.34*continuity;
    // Цветной отклик и широкая полоса света привязаны к крупной форме,
    // тёмные линии текстуры и мелкий шрифт не становятся источниками света.
    vec2 broadSlope=vec2(0.0,0.0);
#ifdef RSE_LIGHT_MAP
    if(anchoredLight==0)
#endif
    broadSlope=vec2(
        luma(pyramidAt(uv+4.0*dx,lod+2.0).rgb-pyramidAt(uv-4.0*dx,lod+2.0).rgb),
        luma(pyramidAt(uv+4.0*dy,lod+2.0).rgb-pyramidAt(uv-4.0*dy,lod+2.0).rgb));
    float response=clamp(dot(broadSlope,incident.xy),-0.17,0.17);
    float energy=incident.z*samePlane*min(1.0,light+0.45*controls.z);
    float diffuse=energy*(0.34*response+0.15*max(0.0,w-m));
#ifndef RSE_DEPTH
    // В оконном режиме остаётся нативная направленная тень игры.
    // Повышаем контраст только там, где углубление видно по обеим
    // сторонам на двух масштабах, независимо от положения яркого окна.
    vec3 xp=pyramidAt(uv+dx*2.0,lod+1.0).rgb;
    vec3 xm=pyramidAt(uv-dx*2.0,lod+1.0).rgb;
    vec3 yp=pyramidAt(uv+dy*2.0,lod+1.0).rgb;
    vec3 ym=pyramidAt(uv-dy*2.0,lod+1.0).rgb;
    float ridge=max(min(luma(xp),luma(xm)),min(luma(yp),luma(ym)));
    float surround=0.25*luma(xp+xm+yp+ym);
    float cavity=smoothstep(.006,.07,ridge-f)*smoothstep(.002,.05,m-f);
    float safe=guard*samePlane*(1.0-grain)*(1.0-smoothstep(.09,.30,edge));
    float contact=controls.z*safe*cavity;
    diffuse=light*safe*clamp(surround-f,0.0,.12)*.16-contact*min(.28*y,.072);
    fill*=1.0-.75*contact;
    // Ненаправленный цветовой отклик должен пережить квантование SDR.
    // Силу на силуэтах уже ограничивают samePlane и continuity.
    energy*=.70;
#ifdef RSE_CAPTURE
    // Захват содержит уже освещённый кадр. Второе равномерное заполнение
    // съедало перепад от лампы к нише. Оставляем подъём глубоких теней,
    // а в полутонах привязываем его к яркости окружающей поверхности.
    float balance=min(1.0,light+controls.z*.65);
    float lowKey=1.0-smoothstep(.09,.42,ambient);
    exposure*=1.0-.76*balance;
    fill*=1.0-.82*balance;
    float shelter=smoothstep(.005,.09,min(m-f,w-f));
    float pocket=max(cavity,shelter)*safe;
    float shapeBand=clamp((f-m)*.32+(m-w)*.68,-.10,.10);
    // Геометрия выводится без параллакса. Отклик сохраняет ориентацию
    // градиента самой поверхности, без привязки направления к камере.
    float curvature=clamp(reliefBand*2.0+shapeBand,-.075,.075);
    relief=curvature*continuity*(1.0-grain);
    float softVolume=clamp(shapeBand*samePlane*(1.0-grain),-.05,.05);
    form+=balance*(softVolume*.48-pocket*min(.13*y,.043));
    form-=balance*lowKey*min(.14*y,.036)*continuity;
    // Полупрозрачная засветка над тёмными объектами разрушает силуэт.
    reflected*=.45+.55*continuity;
    energy*=.58+.42*continuity;
    bloom*=.72;
#endif
#endif
    vec3 spill=chroma*(0.20+0.60*max(response,0.0))*energy*y*(1.0-y);
    form+=clamp(diffuse,-0.14*y,0.10*(1.0-y));
    vec3 delta=spill*continuity+tint*(material+form+exposure)+reflected+bloom;
    float rough=smoothstep(.004,.055,abs(y-f)+.32*length(slope));
    delta+=surfaceResponse(base,mid,f,rough,relief,min(1.0,controls.x+.7*light),controls.y)*samePlane;
#ifdef RSE_DEPTH9
    // Ограничение ps_3_0. Используем уже рассчитанную маску непрерывности.
    delta-=samePlane*controls.z*((base-fine)*.55-.36*(y-f));
#endif
    vec3 result=rgb+guard*clamp(delta,-0.38*rgb,0.34*(1.0-clamp(rgb,0.0,1.0)));
    vec3 neutral=vec3(1.0,1.0,1.0);
    vec3 bounceTint=mix(neutral,tint,0.66);
    return result+min(fill,0.36*y)*bounceTint*(1.0-clamp(result,0.0,1.0));
}
#endif
)RSE"
