/**
 * Два прохода декодера 4× в совместимом OpenGL. Первая цель содержит
 * четыре яркости на квадрант, вторая восстанавливает RGB и исходную альфу.
 */
R"SR(#version 130
uniform sampler2D sourceMap,predictions;
)SR"
#include "fabric_cleanup.inc"
R"SR(
uniform int predict;
uniform sampler2D scaleTable;
vec4 weight(int i){return texelFetch(scaleTable,ivec2(i%12,i/12),0);}
float y(vec3 c){return dot(c,vec3(.299,.587,.114));}
void main(){
    ivec2 pos=ivec2(gl_FragCoord.xy);
    ivec2 size=textureSize(sourceMap,0);
    if(predict!=0){
        ivec2 p=pos/2;
        float samples[49];
        float low=1.,high=0.;
        for(int i=0;i<49;++i){
            ivec2 at=(p+size+ivec2(i%7-3,i/7-3))%size;
            vec4 c=texelFetch(sourceMap,at,0);
            if(c.a<.999){gl_FragColor=vec4(-2.);return;}
            samples[i]=y(c.rgb);
            low=min(low,samples[i]);
            high=max(high,samples[i]);
        }
        float scale=max(.045,high-low);
        if(high-low<.00392){gl_FragColor=vec4(samples[24]);return;}
        vec4 a[24],b[16],c[4];
        for(int j=0;j<24;++j){
            vec4 v=weight(j);
            for(int i=0;i<49;++i)v+=weight(24+i*24+j)*((samples[i]-samples[24])/scale);
            a[j]=max(v,vec4(0.));
        }
        for(int j=0;j<16;++j){
            vec4 v=weight(1200+j);
            for(int i=0;i<96;++i)v+=weight(1216+i*16+j)*a[i/4][i%4];
            b[j]=max(v,vec4(0.));
        }
        for(int j=0;j<4;++j){
            vec4 v=weight(2752+j);
            for(int i=0;i<64;++i)v+=weight(2756+i*4+j)*b[i/4][i%4];
            c[j]=v;
        }
        int row=2*(pos.y%2);
        vec4 phase=pos.x%2==0 ? vec4(c[row].xy,c[row+1].xy):vec4(c[row].zw,c[row+1].zw);
        gl_FragColor=vec4(samples[24])+phase*scale;
        return;
    }
    ivec2 p=pos/4;
    vec4 phase=texelFetch(predictions,pos/2,0);
    vec4 center=texelFetch(sourceMap,p,0);
    if(phase.x< -1.){gl_FragColor=center;return;}
    vec2 f=(vec2(pos%4)-1.5)*.25;
    ivec2 stepDir=ivec2(sign(f));
    vec3 a=texelFetch(sourceMap,(p+size+ivec2(stepDir.x,0))%size,0).rgb;
    vec3 b=texelFetch(sourceMap,(p+size+ivec2(0,stepDir.y))%size,0).rgb;
    vec3 d=texelFetch(sourceMap,(p+size+stepDir)%size,0).rgb;
    vec3 rgb=mix(mix(center.rgb,a,abs(f.x)),mix(b,d,abs(f.x)),abs(f.y));
    float lo=min(min(y(a),y(b)),min(y(d),y(center.rgb)));
    float hi=max(max(y(a),y(b)),max(y(d),y(center.rgb)));
    float target=clamp(phase[2*(pos.y%2)+pos.x%2],lo-.0039,hi+.0039);
    rgb+=.96*(target-y(rgb));
    if(cleanFabric!=0 && center.a>.999)
        rgb=filterFabric(gl_FragCoord.xy*.25/vec2(size),1./vec2(size),rgb,false);
    gl_FragColor=vec4(rgb,center.a);
}
)SR"
