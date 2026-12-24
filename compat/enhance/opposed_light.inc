/**
 * Две встречные доли освещения из восьми выборок пирамиды цвета.
 * Общий фон вычитается до оценки оси. Второй момент даёт ориентацию
 * при равной силе ламп, когда первый момент близок к нулю.
 */
R"DUAL(
#ifdef RSE_DEPTH
#ifdef RSE_PYRAMID
void opposedLight(vec2 uv,float sensitivity,out vec2 axis,out vec3 front,out vec3 back){
    float lod=options.y+4.0;
    vec2 stepUV=scale.xy*exp2(lod)*1.25;
    vec2 x=vec2(stepUV.x,0.0),y=vec2(0.0,stepUV.y);
    vec2 u=(x+y)*.707107,v=(x-y)*.707107;
    vec3 xp=pyramidAt(uv+x,lod).rgb,xm=pyramidAt(uv-x,lod).rgb;
    vec3 yp=pyramidAt(uv+y,lod).rgb,ym=pyramidAt(uv-y,lod).rgb;
    vec3 up=pyramidAt(uv+u,lod).rgb,um=pyramidAt(uv-u,lod).rgb;
    vec3 vp=pyramidAt(uv+v,lod).rgb,vm=pyramidAt(uv-v,lod).rgb;
    // Учитываем энергию насыщенного синего даже при небольшой яркости SDR.
    vec3 metric=vec3(.30,.47,.23);
    vec4 a=vec4(dot(metric,xp),dot(metric,yp),dot(metric,up),dot(metric,vp));
    vec4 b=vec4(dot(metric,xm),dot(metric,ym),dot(metric,um),dot(metric,vm));
    a*=a; b*=b;
    vec4 total=a+b;
    float mean=dot(total,vec4(.125,.125,.125,.125));
    a=max(a-mean,0.0); b=max(b-mean,0.0);
    vec4 d=a-b;
    vec2 direction=d.xy+.707107*vec2(d.z+d.w,d.z-d.w);
    vec2 tensor=vec2(total.x-total.y,total.z-total.w);
    float anisotropy=length(tensor);
    vec2 principal=vec2(anisotropy+abs(tensor.x),tensor.y);
    if(tensor.x<0.0)principal=principal.yx;
    principal/=max(length(principal),.00001);
    // Ориентация оси без знака. При её развороте доли меняются местами.
    if(dot(principal,direction)<0.0)principal=-principal;
    axis=direction+principal*anisotropy*.52;
    axis/=max(length(axis),.00001);
    vec4 projection=vec4(axis,.707107*(axis.x+axis.y),.707107*(axis.x-axis.y));
    vec4 pos=max(projection,0.0),neg=max(-projection,0.0);
    vec4 l=a*pos,r=b*neg;
    front=xp*l.x+yp*l.y+up*l.z+vp*l.w+xm*r.x+ym*r.y+um*r.z+vm*r.w;
    l=a*neg;r=b*pos;
    back=xp*l.x+yp*l.y+up*l.z+vp*l.w+xm*r.x+ym*r.y+um*r.z+vm*r.w;
    float energy=dot(metric,front+back);
    float weight=smoothstep(.008,.18,energy*sensitivity)/(energy+.035);
    front*=weight;
    back*=weight;
}
#endif
#endif
)DUAL"
