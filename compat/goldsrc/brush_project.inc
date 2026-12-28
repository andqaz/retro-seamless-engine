/**
 * Переносит цвет и запечённый свет исходного BSP на выпуклые полосы.
 * Сверка с глубиной отсекает перекрытые стены и движущиеся модели.
 */
R"ARC(#version 120
uniform sampler2D scene,geometry;
varying vec4 original,adjacent;
varying float blend;
void main(){
    if(original.w<=0.)discard;
    vec3 uvz=.5+.5*original.xyz/original.w;
    if(any(lessThan(uvz,vec3(0)))||any(greaterThan(uvz,vec3(1))))discard;
    float z=texture2D(geometry,uvz.xy).r;
    float error=abs(z-uvz.z);
    float tolerance=min(.012*(1.-uvz.z),.000002+1.35*fwidth(uvz.z));
    if(error>tolerance || gl_FragCoord.z>=uvz.z)discard;
    vec4 base=texture2D(scene,uvz.xy);
    gl_FragColor=base;
    if(blend<=0. || adjacent.w<=0.)return;
    vec3 other=.5+.5*adjacent.xyz/adjacent.w;
    if(any(lessThan(other,vec3(0)))||any(greaterThan(other,vec3(1))))return;
    float depthGap=abs(texture2D(geometry,other.xy).r-other.z)/max(.00001,1.-other.z);
    float visibility=1.-smoothstep(.005,.025,depthGap);
    vec3 delta=texture2D(scene,other.xy).rgb-base.rgb;
    float light=dot(delta,vec3(.299,.587,.114));
    float samePaint=1.-smoothstep(.06,.18,length(delta-vec3(light)));
    gl_FragColor.rgb+=blend*visibility*samePaint*clamp(light,-.36,.36);
}
)ARC"
