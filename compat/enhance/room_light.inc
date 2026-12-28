/**
 * Пространственный свет WGL. Восстанавливает мировую точку по глубине,
 * интерполирует энергию видимых ламп и сохраняет цвет вспышек движка.
 */
R"RSE(
uniform sampler3D roomLight;
uniform int supportCount;
uniform vec4 supports[88];
// Два самых ярких видимых источника образуют отдельные полутени.
// Закрытый красный источник уменьшает красную составляющую освещения.
// Высота точки позволяет продолжить тень с пола на прилегающую стену.
vec3 groundContact(vec3 p,vec3 normal,out vec3 direct,float wallGain,float floorGain){
    direct=vec3(0);
    float best=0.0;
    vec3 occlusion=vec3(0.0);
    for(int i=0;i<supportCount;i++){
        vec4 feet=supports[11*i];
        float h=p.z-supports[11*i+1].x;
        float height=clamp(supports[11*i+2].a,3.0,124.0);
        if(h< -3.0 || h>height)continue;
        vec2 a=p.xy-feet.xy,b=p.xy-feet.zw;
        vec2 center=(a+b)*.5;
        float r2=dot(center,center);
        if(r2>(height+26.0)*(height+26.0))continue;
        // Оцениваем принадлежность поверхности текущей позе по расстоянию
        // до оси сечения. Плавный край ограничивает засветку соседних стен.
        float affinity=0.0;
        if(h>1.0 && r2<1600.0){
            float slice=clamp(4.0*h/height-.5,0.0,3.0);
            int index=11*i+7+int(slice);
            vec4 band=mix(supports[index],supports[min(index+1,11*i+10)],fract(slice));
            vec2 offset=center-band.xy;
            float radius=max(3.0,band.w);
            affinity=(1.0-smoothstep(.9,2.7,dot(offset,offset)/(radius*radius)))*smoothstep(1.0,6.0,h);
        }
        // Верхнее сечение может быть уже плеч. Защищаем и выступающие части лица.
        float upper=smoothstep(.68,.86,h/height);
        vec4 crown=supports[11*i+10];
        float head=upper*(1.-smoothstep(1.,1.45,length(center-crown.xy)/max(6.,crown.w*1.3)));
        affinity=max(affinity,head);
        vec3 modelLight=vec3(0);
        // В ортографической проекции нормаль может быть недоступна.
        float ground=dot(normal,normal)<.5?1.:smoothstep(.38,.86,abs(normal.z));
        float floorWeight=(1.0-smoothstep(.4,3.0,abs(h)))*ground;
        float footDistance=min(dot(a,a),dot(b,b));
        float contact=exp2(-footDistance*.054)+.35*exp2(-footDistance*.011);
        vec3 shade=vec3(.31*contact*floorWeight);
        float wall=(1.-smoothstep(.28,.68,abs(normal.z)))*(1.-affinity)*smoothstep(40.,180.,r2);
        for(int j=0;j<2;j++){
            vec4 ray=supports[11*i+1+2*j];
            vec3 color=supports[11*i+2+2*j].rgb;
            if(affinity>best){
                vec3 toLamp=normalize(vec3(-ray.yz,1.0));
                float incident=dot(normal,toLamp);
                modelLight+=color*ray.w*(.52*mix(incident,max(-.24,incident),head)+.12);
            }
            // Проецируем сечения позы на высоту текущей точки стены.
            // На полу уже присутствует маска силуэта, второй след не нужен.
            float facing=smoothstep(.02,.42,dot(normal,normalize(vec3(-ray.yz,1.))));
            if(wall*facing*ray.w>0.001){
                float body=0.;
                // Непрерывная проекция между сечениями без разрывов на наклонных стенах.
                vec4 prev=supports[11*i+7];
                for(int k=1;k<4;k++){
                    vec4 nextBand=supports[11*i+7+k];
                    vec2 start=prev.xy+ray.yz*(prev.z-h);
                    vec2 segment=nextBand.xy+ray.yz*(nextBand.z-h)-start;
                    float t=clamp(dot(center-start,segment)/max(.001,dot(segment,segment)),0.,1.);
                    vec4 part=mix(prev,nextBand,t);
                    prev=nextBand;
                    float travel=part.z-h;
                    vec2 gap=center-part.xy-ray.yz*max(0.,travel);
                    float width=max(2.,part.w)+.095*max(0.,travel);
                    float coverage=exp2(-1.55*dot(gap,gap)/(width*width));
                    body=max(body,coverage*smoothstep(-.18*part.w,2.,travel));
                }
                shade+=.30*wall*facing*body*ray.w*mix(vec3(1),color,.72);
            }
        }
        if(affinity>best){
            direct=modelLight*affinity;
            best=affinity;
        }
        // Протяжённый отражатель даёт расширяющуюся полутень.
        // Две раздельные опоры у пола сходятся к проекции плеч.
        vec4 bounce=supports[11*i+5];
        if(floorWeight>0.0 && bounce.w>0.0){
            vec2 start=vec2(0);
            float soft=0.0;
            for(int k=0;k<4;k++){
                vec4 band=supports[11*i+7+k];
                vec2 endPoint=band.xy+bounce.yz*band.z;
                vec2 segment=endPoint-start;
                float t=clamp(dot(center-start,segment)/(.01+dot(segment,segment)),0.0,1.0);
                vec2 offset=center-start-t*segment;
                vec2 stance=(b-a)*.5*(1.0-smoothstep(.1,1.9,float(k)+t));
                vec2 u=offset-stance,v=offset+stance;
                float blur=2.8+.13*band.z;
                float width=blur*blur+band.w*band.w*(k==0?.14:.85);
                soft=max(soft,exp2(-min(dot(u,u),dot(v,v))/width));
                start=endPoint;
            }
            shade+=.18*bounce.w*floorWeight*soft*mix(vec3(1),supports[11*i+6].rgb,.6);
        }
        occlusion=max(occlusion,min(shade,vec3(.62))*mix(wallGain,floorGain,floorWeight));
    }
    // Соседний персонаж тоже может спроецировать стеновую тень на лицо.
    return occlusion*(1.-smoothstep(.35,.95,best));
}
uniform vec4 roomOrigin,roomScale;
// Оцениваем доступность рассеянного света по объёму BSP.
// На стыке пола с выпуклой стеной две оси могут указывать внутрь
// одной кисти. Проверяем, продолжается ли препятствие по диагонали.
float roomContact(vec3 coord,float freeSpace,vec3 energy,out mat3 gradients){
    vec3 r=roomScale.xyz*27.0;
    vec3 x=vec3(r.x,0,0),y=vec3(0,r.y,0),z=vec3(0,0,r.z);
    vec4 xp=texture3D(roomLight,coord+x),xm=texture3D(roomLight,coord-x);
    vec4 yp=texture3D(roomLight,coord+y),ym=texture3D(roomLight,coord-y);
    vec4 zp=texture3D(roomLight,coord+z),zm=texture3D(roomLight,coord-z);
    gradients=mat3(roomGradient(xp,xm,energy),roomGradient(yp,ym,energy),roomGradient(zp,zm,energy));
    vec3 a=vec3(xp.a,yp.a,zp.a),b=vec3(xm.a,ym.a,zm.a);
    vec3 closure=clamp((freeSpace-min(a,b))/max(freeSpace,.18),0.0,1.0);
    // Внешний угол оставляет открытым направление между двумя
    // закрытыми осями при движении от поверхности в свободное пространство.
    // Для дополнительного затенения нужна третья преграда или узкая щель.
    float third=min(closure.x,min(closure.y,closure.z));
    vec3 gap=1.0-max(a,b);
    float slot=max(gap.x,max(gap.y,gap.z));
    float confidence=smoothstep(.35,.80,freeSpace);
    float enclosed=smoothstep(.58,.94,slot)*confidence;
    float corner=0.;
    if(third>.48){
        vec3 opening=sign(a-b);
        vec4 beyond=texture3D(roomLight,coord+r*opening);
        corner=smoothstep(.48,.94,third)*(1.-smoothstep(.18,.78,beyond.a));
    }
    return max(.55*corner,.65*enclosed);
}
vec3 applyRoomLight(vec2 uv,float z,vec3 raw,vec3 rgb,float power){
    if(roomScale.w<=0.0 || z>=.99999 || z<.0001)return rgb;
    vec4 eye=gl_ProjectionMatrixInverse*vec4(uv*2.0-1.0,z*2.0-1.0,1.0);
    vec3 pos=(gl_ModelViewMatrixInverse*eye).xyz/max(eye.w,.000001);
    vec3 coord=(pos-roomOrigin.xyz)*roomScale.xyz;
    if(any(lessThan(coord,vec3(0))) || any(greaterThan(coord,vec3(1))))return rgb;
    vec4 field=texture3D(roomLight,coord);
    vec3 energy=field.rgb/max(.06,field.a);
)RSE"
#ifdef RSE_CLASSIC_LIGHT
R"RSE(
    float level=luma(raw);
    float shade=smoothstep(.19,.78,luma(energy));
    vec3 tint=energy-vec3(luma(energy));
    float weight=min(1.0,power*2.78)*smoothstep(.02,.32,field.a);
    // Подсвеченные экраны и сигнальные огни сохраняют собственную яркость.
    weight*=1.0-smoothstep(.63,.98,max(raw.r,max(raw.g,raw.b)));
    vec3 correction=vec3(mix(-.35,.42,shade))+.86*tint;
    vec3 bounce=energy*(1.0-level)*.078;
)RSE"
#else
R"RSE(
    // После интерполяции возвращаем соотношение энергий RGB. Каналы
    // в кеше остаются независимыми при переключении цветной лампы.
    vec3 linearLight=energy/max(vec3(.035),1.0-energy);
    float dominant=max(linearLight.r,max(linearLight.g,linearLight.b));
    vec3 incidentLight=linearLight/(1.0+.72*dominant+.28*linearLight);
    float level=luma(raw);
    float shade=smoothstep(.23,.80,luma(energy));
    vec3 tint=incidentLight-vec3(luma(incidentLight));
    float weight=min(1.0,power*2.78)*smoothstep(.02,.32,field.a);
    // Подсвеченные экраны и сигнальные огни сохраняют собственную яркость.
    weight*=1.0-smoothstep(.63,.98,max(raw.r,max(raw.g,raw.b)));
    // Цветная засветка не должна превращаться в серую тень у синих ламп.
    float flux=max(energy.r,max(energy.g,energy.b));
    float spill=smoothstep(.08,.62,flux)*smoothstep(.04,.42,length(tint));
    shade=mix(shade,smoothstep(.19,.78,flux),.48*spill);
    // Цвет приходит из поля ламп. Нейтральное поле не должно синить серую поверхность.
    float chromaLight=smoothstep(.008,.18,length(tint));
    float skin=smoothstep(.02,.13,raw.r-raw.g)*smoothstep(.0,.07,raw.g-raw.b);
    float chromatic=mix(1.10,1.48,chromaLight)*(1.0-.38*skin);
    vec3 correction=vec3(mix(-.33,.39,shade))+chromatic*tint;
    vec3 bounce=incidentLight*(1.0-level)*(.065+.17*spill+.08*chromaLight);
)RSE"
#endif
R"RSE(
    // Цветные изменения света уже содержатся в игровом кадре. Не гасим
    // красный сигнал или вспышку в зоне, затенённой статичной картой.
    float peak=max(raw.r,max(raw.g,raw.b));
    float chroma=peak-min(raw.r,min(raw.g,raw.b));
    float emission=smoothstep(.14,.52,chroma)*smoothstep(.24,.72,peak);
    weight*=1.0-.88*emission;
    // Мягкий переход между прямым и рассеянным светом. Вдали от
    // светильников сохраняем чёрную точку, не высветляя тёмные стены.
    float pool=smoothstep(.51,.81,luma(energy));
    float mid=4.0*level*(1.0-level);
    vec3 delta=rgb*correction+bounce*smoothstep(.025,.20,level)
                          +mid*(.41*pool-.042)*energy;
    // Положительный вклад ограничен свободным диапазоном каждого канала.
    // Так надписи и фактура ткани сохраняются при пересечении пучков.
    vec3 headroom=max(vec3(.005),1.0-rgb);
    vec3 gain=max(vec3(0),delta);
    vec3 lit=rgb+weight*(min(vec3(0),delta)+gain*headroom/(headroom+1.23*gain));
    lit*=1.0-.12*weight*(1.0-shade)*smoothstep(.07,.26,level);
    mat3 gradients;
    float recess=roomContact(coord,field.a,energy,gradients);
    vec3 normal=vec3(0);
    if(eye.w>0.0 && abs(gl_ProjectionMatrix[2][3]+1.0)<.001){
        normal=roomNormal(uv,z,eye);
        lit+=weight*directionalResponse(normal,gradients,raw,lit,energy);
    }
)RSE"
#ifdef RSE_CLASSIC_LIGHT
R"RSE(
    lit*=1.0-weight*recess*mix(.36,.17,shade);
    vec3 direct;
    // Для яркого пола используем высоту опоры. Экранная нормаль
    // ненадёжна у самой подошвы, где соседний пиксель попадает на обувь.
    vec3 shadow=groundContact(pos,normal,direct,weight,min(1.0,power*2.78));
    float influence=weight*smoothstep(.015,.22,luma(energy))*smoothstep(.025,.16,level);
    lit+=influence*lit*(min(direct,vec3(0))+max(direct,vec3(0))*(1.0-lit));
    return lit*(1.0-shadow);
)RSE"
#else
R"RSE(
    lit*=1.0-weight*recess*mix(.44,.22,shade);
    vec3 direct;
    // Для яркого пола используем высоту опоры. Экранная нормаль
    // ненадёжна у самой подошвы, где соседний пиксель попадает на обувь.
    vec3 shadow=groundContact(pos,normal,direct,weight,min(1.0,power*2.78));
    float influence=weight*smoothstep(.015,.22,luma(energy))*smoothstep(.025,.16,level);
    lit+=influence*lit*(min(direct,vec3(0))+max(direct,vec3(0))*(1.0-lit));
    // Интегрируем только освещённую часть воздуха между камерой и поверхностью.
    vec3 camera=gl_ModelViewMatrixInverse[3].xyz;
    vec3 path=pos-camera;
    vec3 scatter=vec3(0.0);
    for(int i=0;i<6;i++){
        vec3 sampleCoord=coord-path*roomScale.xyz*((float(i)+.5)/6.0);
        vec4 air=texture3D(roomLight,sampleCoord);
        float bright=max(air.r,max(air.g,air.b));
        float saturation=bright-min(air.r,min(air.g,air.b));
        scatter+=air.rgb*air.rgb*smoothstep(.50,.93,bright)*(.34+1.62*saturation);
    }
    float density=min(.19,length(path)*.00052)*min(1.0,power*2.78);
    // Сохраняем фактуру в собственной тени до применения падающей тени.
    float toe=1.0-smoothstep(.025,.19,luma(lit));
    lit=mix(lit,max(lit,rgb*.68),toe);
    vec3 shaded=lit*(1.0-shadow);
    vec3 airLight=(1.0-shaded)*scatter*(density/6.0)*(1.0-shadow)*smoothstep(.02,.27,level);
    return finishLight(shaded+airLight,weight);

)RSE"
#endif
R"RSE(
}
)RSE"
