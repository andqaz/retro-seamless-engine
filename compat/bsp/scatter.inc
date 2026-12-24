/**
 * Мягкое рассеяние вокруг ярких областей и адаптация к локальной экспозиции.
 * Изменение цвета ограничено в тенях и на насыщенных источниках.
 */
R"(#version 150 core
in vec2 uv;
out vec4 outputColor;
uniform sampler2D sourceImage;
uniform vec4 camera;
uniform vec4 orb[4], tint[4];
// Интеграл плотности (1-r²) вдоль хорды единичного шара.
vec3 volume(){
    vec3 ray=normalize(vec3((uv*2.-1.)*camera.xy,1.));
    vec3 sum=vec3(0.);
    for(int i=0;i<int(camera.z);i++){
        vec3 p=orb[i].xyz;
        float along=max(0.,dot(p,ray));
        vec3 gap=p-along*ray;
        float chord=max(0.,1.-dot(gap,gap));
        sum+=tint[i].rgb*orb[i].w*chord*sqrt(chord)/(1.+5.*dot(gap,gap));
    }
    return sum;
}
float lum(vec3 c){return dot(c,vec3(.25,.63,.12));}
vec3 scatter(vec3 c){
    float peak=max(max(c.r,c.g),c.b);
    return c*smoothstep(.38,.95,peak);
}
void main(){
    vec3 c=texelFetch(sourceImage,ivec2(gl_FragCoord.xy),0).rgb;
    float l=lum(c);
    float lod=clamp(log2(float(textureSize(sourceImage,0).y)/720.),-.6,1.5);
    vec3 nearColor=textureLod(sourceImage,uv,2.6+lod).rgb;
    vec3 middle=textureLod(sourceImage,uv,4.8+lod).rgb;
    vec3 room=textureLod(sourceImage,uv,6.4+lod).rgb;
    vec3 haze=volume()+.15*scatter(nearColor)+.18*scatter(middle)+.10*scatter(room);
    // Цвет широкого отражения сохраняет насыщенность ярких панелей.
    vec3 chroma=max(middle-vec3(lum(middle)),vec3(0.));
    haze+=.18*chroma*smoothstep(.18,.65,lum(middle))*(1.-smoothstep(.5,.9,l));
    float exposure=1.+.115*(1.-smoothstep(.08,.42,lum(room)));
    float key=clamp(l-lum(middle),-.16,.21);
    float protect=smoothstep(.012,.085,l)*(1.-smoothstep(.68,.98,l));
    float warm=smoothstep(.025,.34,room.r-room.b);
    vec3 adaptation=mix(vec3(.97,1.,1.06),vec3(.90,1.01,1.24),warm);
    vec3 reflected=vec3(.35,.65,1.)*min(.031,.21*max(0.,room.r-room.b));
    vec3 radiance=c*exposure*adaptation*(1.+.76*key)+reflected*(1.-smoothstep(.12,.42,l));
    radiance+=.15*c*smoothstep(.19,.62,l);
    // Ограничение по старшему каналу не превращает жёлтый свет в белый.
    float peak=max(c.r,max(c.g,c.b));
    float mask=1.-smoothstep(.52,.94,peak);
    vec3 result=mix(c,radiance,protect*mask)+haze*(1.-c)*mask;
    result*=1.-.105*(1.-smoothstep(.08,.32,l))*protect;
    result=mix(result,c,smoothstep(.87,.995,peak));
    vec3 excess=max(result-.77,0.);
    result=min(result,.77)+excess/(1.+excess*2.1);
    result=mix(result,c,smoothstep(.79,.99,peak));
    outputColor=vec4(result,1.);
}
)"