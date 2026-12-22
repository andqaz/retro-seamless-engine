/**
 * Восстановление четырёх фаз яркости по окрестности 5×5.
 * Применяется при заполнении кеша текстур. Коэффициенты загружаются
 * из material_network.hpp при смене типа материала.
 */
R"NET(
#ifdef RSE_WORLD_NET
uniform vec4 coefficients[737];
uniform sampler2D predictions;
uniform int predictOnly,characterMode;
#ifdef RSE_WIDE_NET
uniform sampler2D wideTable;
#endif
vec4 weightAt(int index){
#ifdef RSE_WIDE_NET
    if(characterMode==0)return texelFetch(wideTable,ivec2(index%83,index/83),0);
#endif
    return coefficients[index];
}
vec4 worldResidual(vec2 origin,vec2 size,vec4 center){
    float patchY[25];
    float peak=0.0;
    for(int i=0;i<25;++i){
        vec2 offset=vec2(i%5-2,i/5-2);
        vec2 at=origin+offset;
        if(characterMode!=0)at=clamp(at,vec2(0),size-1.0);
        vec4 c=textureLod(sourceMap,(at+.5)/size,0.0);
        float v=abs(c.a-center.a)<.004?lum(c.rgb-center.rgb):0.0;
        patchY[i]=v;
        peak=max(peak,abs(v));
    }
    if(peak<.001)return vec4(0.0);
    // Атласы персонажей используют специализированные компактные веса.
#ifdef RSE_WIDE_NET
    int n=characterMode==0?24:12;
    vec4 first[24],second[16];
#else
    const int n=12;
    vec4 first[12],second[8];
#endif
    int m=n*2/3;
    int outputBase=26*n+m*(4*n+1);
    for(int i=0;i<n;++i){
        int start=i*26;
        vec4 v=weightAt(start);
        for(int j=0;j<25;++j)v+=weightAt(start+1+j)*patchY[j];
        first[i]=max(v,vec4(0));
    }
    for(int i=0;i<m;++i){
        int start=26*n+i*(4*n+1);
        vec4 v=weightAt(start);
        for(int j=0;j<n;++j){
            int k=start+1+4*j;
            v+=mat4(weightAt(k),weightAt(k+1),weightAt(k+2),weightAt(k+3))*first[j];
        }
        second[i]=max(v,vec4(0));
    }
    vec4 r=weightAt(outputBase);
    for(int j=0;j<m;++j){
        int k=outputBase+1+4*j;
        r+=mat4(weightAt(k),weightAt(k+1),weightAt(k+2),weightAt(k+3))*second[j];
    }
    r-=dot(r,vec4(.25));
    vec4 a=abs(r);
    float amplitude=max(max(a.x,a.y),max(a.z,a.w));
    r*=min(1.0,.55*peak/max(.000001,amplitude));
    if(characterMode!=0)return characterDetail(patchY,r,center.rgb);
    return r;
}
#endif
)NET"
