/**
 * Два прохода фильтрации по маске покрытия. Значение накопленного
 * затемнения не влияет на плотность тени. Глубина защищает передний план.
 */
R"RSE(#version 120
uniform sampler2D mask;
uniform sampler2D sceneZ;
uniform vec2 stepUV,inverseSize;
uniform int vertical;
float sampleMask(vec2 uv) {
    float v=texture2D(mask,uv).r;
    return vertical!=0 ? v : 1.0-smoothstep(0.88,0.996,v);
}
void main() {
    vec2 uv=gl_FragCoord.xy*inverseSize;
    float z=texture2D(sceneZ,uv).r;
    // Буфер маски хранит глубину в момент первой проекции. Сравнение с
    // итоговой сценой не даёт нарисовать тень поверх более поздней модели.
    gl_FragDepth=max(0.0,z-max(.00000024,.006*(1.0-z)));
    float value=sampleMask(uv);
    // Сравнение с касательной сохраняет размытие на наклонных поверхностях.
    float forward=texture2D(sceneZ,uv+stepUV).r-z;
    float backward=z-texture2D(sceneZ,uv-stepUV).r;
    float slope=abs(forward)<abs(backward)?forward:backward;
    float sum=value,weight=1.0;
    for(int i=-5;i<=5;i++) {
        if(i==0)continue;
        vec2 p=uv+float(i)*stepUV;
        float gap=abs(texture2D(sceneZ,p).r-z-float(i)*slope)/max(1.0-z,0.00005);
        float w=exp(-0.105*float(i*i))*(1.0-smoothstep(0.003,0.024,gap));
        weight+=w;
        sum+=w*sampleMask(p);
    }
    float coverage=sum/weight;
    if(vertical==0)gl_FragColor=vec4(coverage);
    else gl_FragColor=vec4(vec3(1.0)-vec3(0.30,0.29,0.27)*coverage,1.0);
}
)RSE"
