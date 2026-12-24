/**
 * Направление и цвет падающего света по восьми секторам пирамиды кадра.
 * Общий код GLSL/HLSL для освещения поверхностей и проверки видимости.
 * Поле пересчитывается на GPU, история координат камеры не требуется.
 */
R"RSE(
#ifdef RSE_PYRAMID
// xy — направление к источнику в координатах текстуры, z — уверенность.
// При встречном свете энергия остаётся рассеянной, угол не выбирается.
vec3 incidentResponse(vec2 uv,out vec3 tint,float sensitivity) {
    float level=options.y+4.0;
    vec2 stepUV=scale.xy*exp2(level)*1.25;
    vec2 x=vec2(stepUV.x,0.0),y=vec2(0.0,stepUV.y);
    vec2 u=(x+y)*0.707107,v=(x-y)*0.707107;
    vec3 xp=pyramidAt(uv+x,level).rgb,xm=pyramidAt(uv-x,level).rgb;
    vec3 yp=pyramidAt(uv+y,level).rgb,ym=pyramidAt(uv-y,level).rgb;
    vec3 up=pyramidAt(uv+u,level).rgb,um=pyramidAt(uv-u,level).rgb;
    vec3 vp=pyramidAt(uv+v,level).rgb,vm=pyramidAt(uv-v,level).rgb;
    vec4 a=vec4(luma(xp),luma(yp),luma(up),luma(vp));
    vec4 b=vec4(luma(xm),luma(ym),luma(um),luma(vm));
    // Квадрат яркости приближает энергию в линейном пространстве SDR.
    // Смещение фона вычитается симметрично, без порогового выбора лампы.
    a*=a*sensitivity;
    b*=b*sensitivity;
    vec4 d=a-b;
    vec2 moment=d.xy+0.707107*vec2(d.z+d.w,d.z-d.w);
    float power=dot(a+b,vec4(1.0,1.0,1.0,1.0));
    float magnitude=length(moment);
    float confidence=smoothstep(0.04,0.50,magnitude/(0.08+power))
                    *smoothstep(0.025,0.28,magnitude);
    vec3 sum=xp*a.x+xm*b.x+yp*a.y+ym*b.y+up*a.z+um*b.z+vp*a.w+vm*b.w;
    tint=clamp((sum-luma(sum))/max(0.08,luma(sum)),-0.45,0.65);
    return vec3(moment/max(magnitude,0.0001),confidence);
}
vec3 incidentLight(vec2 uv,out vec3 tint) {
    return incidentResponse(uv,tint,1.0);
}
#endif
)RSE"
