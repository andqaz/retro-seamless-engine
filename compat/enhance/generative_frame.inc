/**
 * Вывод пространственной сети с согласованными светом и материалами.
 * Сочетает карты NeuralPass с одним исходным кадром, защищает штрихи HUD.
 * Используется вместо цепочки повторного повышения контраста.
 */
R"RSE(
#ifdef RSE_CAPTURE
)RSE"
#include "pbr_resolve.inc"
R"RSE(
Texture2D irradianceMap : register(t8);
// В обоих путях вывода свет накладывается после восстановления текстур.
// Сохраняем чёрный, насыщенные блики и штрихи интерфейса.
float3 screenBounce(float4 transport,float3 c,float contrast,float lightLevel) {
    float receiver=smoothstep(.018,.11,luma(c))*(1.-smoothstep(.66,.95,luma(c)));
    float weight=receiver*saturate(lightLevel*2.8)*(1.-smoothstep(.17,.48,contrast));
    // Ограничиваем общий белый компонент в тени, сохраняя цвет отражателя.
    float neutral=luma(transport.rgb);
    float3 spill=transport.rgb-neutral*(.33+.25*saturate(transport.w*2.));
    float3 reflected=spill*(.44+.65*c)*(1.-c);
    return weight*clamp(reflected-c*transport.w*.58,-.09,.115);
}
// Мягкое разделение освещённых и затенённых плоскостей. Поправка
// ограничена цветом материала, чёрным и белым уровнями исходного SDR.
float3 sceneFinish(float3 lit,float3 c,float3 middle,float3 room,float4 flux,float edge,float keep,float lightLevel) {
    float y0=luma(c), region=luma(room), plane=luma(middle);
    float mask=smoothstep(.018,.11,y0)*(1.-smoothstep(.70,.94,y0));
    mask*=(1.-keep)*(1.-smoothstep(.17,.43,edge))*saturate(lightLevel*2.78);
    // Масштабируем цвет поверхности целиком, чтобы тени сохраняли насыщенность.
    float envelope=clamp(plane-region,-.16,.16);
    float dusk=(1.-smoothstep(.055,.19,region))*smoothstep(-.045,.09,envelope);
    float gain=.54*envelope-.27*flux.a+.17*dusk*(1.-flux.a);
    // На равномерном грунте рассеянный свет уже учтён в screenBounce.
    // Дополнительный перенос разрешаем только около ярких источников.
    float energy=luma(flux.rgb);
    float source=smoothstep(.075,.28,energy)*smoothstep(.16,.4,max(region,plane));
    float3 spill=flux.rgb*source*(1.-flux.a)*.27;
    float3 delta=lit*gain+(1.-lit)*spill;
    return lit+mask*clamp(delta,-lit*.24,min(.10,lit*.32));
}
Texture2D spatialResidual : register(t5);
// Поперечный профиль оцениваем по двум радиусам уже собранной окрестности.
// Для плоской поверхности и резкой границы силуэта перенос отключается.
float3 reliefProfile(float3 nearby,float3 surface,float3 c,float4 axial,float4 corners,float4 mat) {
    float2 gradient=axial.yw-axial.xz;
    gradient+=.5*float2(corners.y+corners.w-corners.x-corners.z,
                         corners.z+corners.w-corners.x-corners.y);
    float edge=length(gradient);
    float3 curvature=surface-nearby;
    float support=smoothstep(.010,.045,edge)*(1.-smoothstep(.065,.17,edge));
    float tint=mat.z*.36+.14;
    float3 feature=lerp(luma(curvature),curvature,tint);
    float3 contour=clamp(.68*feature+.28*(c-surface),-.046,.046);
    return support*contour;
}

// Прохладный рассеянный свет с сохранением яркости SDR. Цвет источника
// остаётся локальным, температура не меняется от средней яркости экрана.
float3 ambientBalance(float3 rgb,float3 original,float3 nearby,float3 room,float strength) {
    float y=luma(original);
    float saturation=max(original.r,max(original.g,original.b))-min(original.r,min(original.g,original.b));
    float warm=smoothstep(.14,.40,original.r-original.b);
    float emitter=smoothstep(.52,.86,original.r)*warm;
    float neutral=1.-smoothstep(.21,.58,saturation);
    float range=smoothstep(.055,.23,y)*(1.-smoothstep(.67,.97,y));
    float localWarm=clamp(.65*(nearby.r-nearby.b)+.35*(room.r-room.b),-.2,.32);
    float adaptation=clamp(.86+1.7*localWarm,.26,1.35);
    float weight=range*neutral*(1.-emitter)*strength*adaptation;
    float3 cool=float3(-.112,.024,.183);
    cool-=luma(cool);
    float3 change=cool*(.62*min(y,.44)+.036)*weight;
    return rgb+clamp(change,-max(rgb,0.)*.7,max(1.-rgb,0.)*.65);
}

float3 renderGenerated(float2 uv,float3 c,float3 a,float3 b,float3 d,float3 e,
                       float3 lo,float3 hi,float4 axial,float4 corners,float3 nearby,float keep) {
    float2 p=scale.xy;
    float l=luma(c);
    float4 mat=materialMap.SampleLevel(diffuseSampler,uv,0);
    float4 scene=sceneMap.SampleLevel(diffuseSampler,uv,0);
    float4 flow=flowMap.SampleLevel(diffuseSampler,uv,0);
    // Фиксированная окрестность без смещения по фазе mip-уровня.
    float3 nearColor=lerp(nearby,.25*(a+b+d+e),.43);
    float3 midColor=pyramidAt(uv,4.).rgb;
    // Вероятность материала дополняем устойчивым к синему освещению
    // признаком цвета. Одиночный красный пиксель не задаёт материал.
    float3 local=lerp(nearColor,midColor,.45);
    float red=(local.r-local.g)/max(.14,luma(local));
    float warmSurface=smoothstep(.025,.13,red)*(1.-smoothstep(.32,.68,red));
    float skin=saturate(mat.y*.65+warmSurface*.84)*smoothstep(.03,.17,luma(local))*(1.-smoothstep(.04,.19,local.b-local.r));
    float3 room=pyramidAt(uv,6.).rgb;
    float nearY=luma(nearColor),mid=luma(midColor),wide=luma(room);
    float light=saturate(scale.z+.24*finishing.z);
    float contrast=luma(hi-lo);
    float plane=1-smoothstep(.065,.23,abs(l-nearY)+.3*abs(nearY-mid));
    float shadow=smoothstep(.025,.24,l)*(1-smoothstep(.76,.97,l));
    float matte=1-smoothstep(.18,.47,contrast);
    float band=clamp(mid-wide,-.16,.16);
    // Низкие частоты корректируем отдельно от деталей. Оттенок сохраняем
    // и на нейтральных материалах, и при движении за границей экрана.
    float3 tint=(scene.rgb-.5)*.22;
    float ambient=smoothstep(.08,.56,wide);
    float tone=clamp(luma(tint),-min(.04,.08*l),.056);
    float chroma=smoothstep(.004,.08,length(c-l)+length(room-wide));
    float3 indirect=clamp(tint-luma(tint),-.026,.026)*chroma;
    float orientation=(mat.x-.48)*smoothstep(.008,.09,abs(nearY-mid)+abs(band));
    float continuity=1.-smoothstep(.035,.15,abs(nearY-mid)+.42*contrast);
    float contact=smoothstep(.08,.74,scene.w)*plane*shadow*continuity;
    float diffuse=plane*(.30*tone+.042*orientation+.05*band);
    float directional=.012*band+.023*clamp(nearY-mid,-.085,.085);
    float3 base=c+light*matte*shadow*(diffuse+plane*(.72*indirect+directional));
    // Сохраняем цвет поверхности в полутени и не усиливаем границы HUD.
    base-=contact*finishing.z*matte*min(.046,.095*l)*(.51+.45*ambient)*lerp(1.,clamp(c/max(l,.04),.45,1.55),.65);
    // Рассеяние окрашенного света вокруг ярких поверхностей. Расчёт
    // использует исходный кадр, без смещения относительно камеры.
    float4 illumination=irradianceMap.SampleLevel(diffuseSampler,uv,0);
    float3 energy=options.w>0.?0.:illumination.rgb;
    // Окклюзия действует только при локальной опоре на контактную тень.
    if(options.w<=0.)base-=c*illumination.w*contact*matte*light*.35;
    float3 glow=max(midColor-.58,0.)+max(nearColor-.81,0.);
    float3 reflection=max(0.,energy-room*room*.62);
    // Отделяем цвет лампы от её яркости. Свет меняет оттенок приёмника,
    // не сдвигая экспозицию всего помещения.
    float3 spill=energy-luma(energy);
    base+=clamp(spill,-.12,.12)*light*shadow*plane*.31;
    base+=finishing.y*reflection*matte*shadow*(.10+.16*mat.z);
    float spec=mat.z*smoothstep(.018,.15,nearY-mid)*plane;
    base+=finishing.y*(1-c)*(.045*glow+.095*spec);
    // Симметричное ядро вместо первого mip-уровня. Центр не зависит
    // от чётности координат лица при сдвиге на один пиксель.
    float3 smoothColor=c*.32+(a+b+d+e)*.17;
    float textureBand=abs(nearY-mid);
    float smoothArea=1.-smoothstep(.022,.115,contrast);
    float noise=abs(l-.25*dot(axial,float4(1,1,1,1)));
    float confidence=matte*(1-smoothstep(.021,.085,noise));
    // Тон снимка задаёт игра. Сеть добавляет только фактуру в пределах
    // исходного диапазона, без повторного усиления уже резких граней.
    float strength=saturate(amount.w*1.55+finishing.x*1.25+amount.x);

    float guard=smoothstep(.012,.14,l)*(1.-smoothstep(.77,.97,l));

    float3 profile=reliefProfile(nearby,smoothColor,c,axial,corners,mat);
    // Разделяем переход тона и мелкую фактуру. Соседи из другой
    // области цвета получают малый вес, чтобы не размывались глаза и швы.
    float3 fine=c-smoothColor;
    float coherent=1.-smoothstep(.013,.065,length(fine));
    float3 chromatic=fine-luma(fine);
    float3 detail=profile*plane*(.21+.31*skin)*guard;
    detail-=skin*coherent*(.82*chromatic+.45*luma(fine))*guard;
    float3 hue=lerp(1.,clamp(c/max(.05,l),.45,1.5),.4);
    // Различаем линии и широкие складки по знаку кривизны на двух масштабах.
    // На размытых краях век и волос сохраняем светлую и тёмную стороны,
    // а в однородных местах не синтезируем зерно.
    float curve=luma(smoothColor)-nearY;
    float ridge=l-nearY;
    float supported=smoothstep(.00002,.00064,curve*ridge);
    float arc=clamp(.56*curve+.28*ridge,-.037,.037);
    float fiber=clamp(mat.w-.22,0.,.65);
    float lineSupport=plane*guard*(1.-smoothstep(.045,.135,contrast));
    detail+=hue*arc*lineSupport*supported*(.52+.30*skin+.26*fiber);
    // Взвешиваем знак широкого рисунка локальной кривизной. На ровной
    // поверхности выход декодера не должен менять средний тон.
    float broad=(flow.w-.5)*.038*(1.-.85*skin)*plane*matte*smoothstep(.1,.35,l)*
        (1.-smoothstep(.72,.98,l))*smoothstep(.003,.025,abs(curve));
    // Разворачиваем предсказание сети без интерполяции фаз.
    int2 pixel=int2(uv/scale.xy);
    float4 phases=spatialResidual.Load(int3(pixel/2,0));
    float prediction=phases[(pixel.x&1)+2*(pixel.y&1)];
    float limit=min(.044,.002+.35*contrast+.08*textureBand);
    float recovered=clamp(prediction*1.32,-limit,limit);
    // Снижаем усиление слабого зерна на коже, сохраняя складки и волосы.
    float structured=smoothstep(.012,.055,abs(l-nearY)+.4*textureBand);
    float gain=lerp(.46,.80,structured)*(1.-skin*(.68-.48*structured));
    detail+=recovered*hue*guard*plane*(.52+.48*smoothArea)*gain;
    // Крупные тексели с выборкой ближайшего соседа образуют плато.
    // Корректируем только перепад между соседними плато, не затрагивая
    // плавный градиент, тонкие штрихи и контрастные края интерфейса.
    float4 jumps=abs(axial-l);
    float2 opposite=min(jumps.xz,jumps.yw);
    float2 steps=max(jumps.xz,jumps.yw);
    float2 terrace=(1.-smoothstep(.001,.006,opposite))*smoothstep(.009,.032,steps)
                   *(1.-smoothstep(.065,.125,steps));
    float3 blend=(a+b-2.*c)*terrace.x+(d+e-2.*c)*terrace.y;
    float support=1.-smoothstep(.04,.105,length(blend));
    base+=strength*support*.28*blend;
    // На повторяющихся текселях ограничиваем суммарную поправку сети и фильтров,
    // чтобы мягкая тень не превращалась в пятно с резкой границей.
    float ceiling=.011+.38*min(contrast,.085)+.12*min(textureBand,.075);
    // Не переносим контраст с соседнего материала на кожу. Если локальный
    // градиент продолжается на диагоналях, уточняем освещённый и теневой склоны.
    float2 normal=axial.yw-axial.xz;
    float2 diagonalSlope=float2(corners.y+corners.w-corners.x-corners.z,
                                corners.z+corners.w-corners.x-corners.y);
    float structureWeight=smoothstep(.00008,.0024,dot(normal,diagonalSlope));
    float portrait=skin*guard*matte*structureWeight*(1.-smoothstep(.11,.28,contrast));
    float signedRidge=clamp(.45*(l-nearY)+.55*(l-luma(smoothColor))*3.,-.085,.085);
    float shapeTrust=1.-smoothstep(.09,.23,abs(nearY-mid));
    float shaping=portrait*shapeTrust*strength;
    // Ограничиваем затемнение глазниц и сохраняем исходный оттенок теней.
    float relief=signedRidge*.37+clamp(recovered,-.032,.032)*.82;
    float3 sculpt=hue*max(relief,-.093*l);
    base+=light*skin*plane*shadow*matte*min(.038,.18*max(nearY-mid,0.))*(1.-c);
    base+=shaping*sculpt;
    // Нестабильную фактуру отличаем от линии по согласованности осей
    // и диагоналей. На шуме ослабляем именно добавку декодера.
    float stableDetail=.26+.74*max(structureWeight,supported);
    float3 restored=base+stableDetail*confidence*strength*clamp(detail*(1.1+.75*mat.w),-ceiling,ceiling);
    restored+=strength*broad*hue*(1.-smoothstep(.028,.11,textureBand));
    // Движение определяет, можно ли взять историю для сглаживания.
    if(options.x==2 && flow.z>.05) {
        float2 offset=round(flow.xy*64-32);
        float3 prior=historyAt(uv+offset*p).rgb;
        float3 delta=abs(prior-c);
        float trust=flow.z*(1-smoothstep(.006,.045,max(delta.r,max(delta.g,delta.b))));
        restored+=(clamp(prior,lo,hi)-c)*(.105*trust*matte);
    }
    float3 coverage=contourCoverage(uv,c,axial,corners,amount.z+.28*finishing.w);
    // Плавно ослабляем поправку у чёрного и белого. При наличии тумана
    // широкие градиенты сохраняют исходный цвет и плотность.
    float exposure=light*.065*l*(1.-smoothstep(.055,.22,l));
    float lowResponse=lowLightRelief(l,nearY,mid,axial,corners,structureWeight,skin,recovered);
    restored+=exposure+step(.0001,strength)*lowResponse*hue*matte*saturate(light+strength*.50);
    restored+=(restored-luma(restored))*amount.y*.026;
    restored=ambientBalance(restored,c,midColor,room,saturate(amount.y*2.95)*saturate(finishing.z*1.25)*(1.-.87*skin));
    // Холодный рассеянный свет в нейтральных тенях и мягкое заполнение
    // участков тёплого материала. Чистый чёрный и цветные лампы не трогаем.
    float3 shade=lowLightBounce(c,l,nearColor,mid,light)*.42;
    restored+=shade*matte;
    if(options.w>0.)restored+=screenBounce(illumination,c,contrast,scale.z);
    float3 lit=lerp(preserveHighlights(c,restored),c,keep);
    lit=protectShadow(c,lit,l,contrast);
    if(options.w>0.){
        lit=sceneFinish(lit,c,midColor,room,illumination,contrast,keep,scale.z);
        // Деталь между двумя масштабами без усиления одиночных пикселей.
        float meso=nearY-luma(pyramidAt(uv,2.6).rgb);
        float trustBand=continuity*.55*confidence*(1.-keep)*(1.-.68*mat.y)*smoothstep(.022,.12,l);
        float reliefGain=clamp((meso+.38*(l-nearY))/(.16+l),-.19,.19);
        lit+=step(.0001,strength)*lit*reliefGain*trustBand*saturate(amount.y*3.)*(.75+.62*mat.z);
        float coveragePBR=continuity*confidence*matte*(1.-keep)*smoothstep(.018,.082,l)*(1.-smoothstep(.69,.94,l));
        lit+=materialLighting(uv,lit,axial,corners,illumination)*coveragePBR*saturate(scale.z*2.78)*saturate(finishing.x*3.);
        float grade=(1.-keep)*matte*saturate(scale.z*2.78)*(1.-smoothstep(.18,.45,contrast));
        lit=finishLight(lit,grade);
    }
    // Ограничиваем перенос яркости с фона, сохраняя сглаживание силуэта.
    float crossEdge=smoothstep(.032,.16,abs(mid-nearY))*(1.-smoothstep(.015,.09,abs(l-nearY)));
    float shift=luma(lit-c);
    float excess=shift-clamp(shift,-.025,.018);
    lit-=crossEdge*excess;
    lit=cleanSurface(c,a,b,d,e,lit,(1.-keep)*(strength==0.?1.:saturate(strength*1.6)));
    // Сглаживание и отражённый свет применяются после основной маски.
    // Восстанавливаем исходный цвет на штрихах, включая полупрозрачный край.
    if(strength==0.) {
        float3 mean=.25*(a+b+d+e);
        float2 axes=abs(float2(luma(a-b),luma(d-e)));
        float disorder=smoothstep(.012,.07,min(axes.x,axes.y));
        float soft=disorder*(1.-smoothstep(.085,.23,contrast));
        // Отдельная полоса для пятен крупнее одного пикселя.
        float3 stain=c-midColor;
        float flat=1.-smoothstep(.035,.105,length(stain));
        float uniformity=1.-smoothstep(.045,.14,contrast);
        float dxNoise=abs(luma(a+b)-2.*l);
        float dyNoise=abs(luma(d+e)-2.*l);
        float isolated=min(dxNoise,dyNoise)/(.003+max(dxNoise,dyNoise));
        float3 change=lit-c-lerp(.10,.54,isolated)*flat*uniformity*stain;
        float3 filtered=c+change*(1.-.42*disorder)+clamp(mean-c,-.042,.042)*(.32*soft);
        return saturate(lerp(filtered+(coverage-c)*(1.-disorder),c,keep));
    }
    return saturate(lit+(coverage-c));
}
#endif
)RSE"
