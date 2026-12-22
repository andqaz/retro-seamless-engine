/**
 * Подавление палитрового шума в общем проходе OpenGL и Direct3D.
 * Использует готовую пирамиду кадра и соседние выборки освещения.
 * Возвращает поправку RGB и степень подавления ложного рельефа в альфе.
 */
R"CLEAN(
#ifdef RSE_PYRAMID
vec4 textureCleanup(vec3 base,vec3 fine,vec3 mid,vec3 ring,vec4 neighbors,
                    float edge,float amount){
    float y=luma(base);
    vec4 delta=neighbors-y;
    float spread=max(max(abs(delta.x),abs(delta.y)),max(abs(delta.z),abs(delta.w)));
    // Парные выборки с двух сторон линии отличают шов от пятен.
    vec2 curvature=abs(delta.xz+delta.yw);
    float ridge=abs(curvature.x-curvature.y);
    float tilt=length(delta.xz-delta.yw);
    float guard=(1.0-smoothstep(.043,.13,spread))*(1.0-smoothstep(.04,.135,edge));
    guard*=1.0-smoothstep(.012,.054,max(ridge,tilt));
    vec3 foundation=mix(fine,ring,.52);
    vec3 coarse=mid-foundation;
    float same=1.0-smoothstep(.018,.068,length(coarse));
    vec3 residual=base-foundation-.32*same*coarse;
    float grey=luma(residual);
    vec3 chroma=residual-grey;
    guard*=1.0-smoothstep(.035,.10,length(chroma));
    float clean=guard*amount;
    // Ограничиваем воздействие на яркость, особенно у тёмного контура.
    vec3 correction=.70*chroma+.18*clamp(grey,-.027,.027);
    return vec4(correction*clean,clean);
}
#endif
)CLEAN"
