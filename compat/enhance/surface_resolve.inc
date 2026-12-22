/**
 * Восстанавливает наклонные контуры и световой рельеф для D3D11.
 * Использует окрестность исходного пикселя из shader.hpp и уровни пирамиды.
 * Не требует данных конкретного движка и не меняет буфер истории.
 */
R"RSE(
#ifdef RSE_CAPTURE
// Сравниваем градиент по осям с диагональными соседями. Тонкие линии,
// текст и ортогональные ступени без продолжения не смешиваем с фоном.
float3 contourCoverage(float2 uv,float3 c,float4 sides,float4 corners,float strength) {
    float2 gradient=sides.yw-sides.xz;
    float2 across=float2(corners.y+corners.w-corners.x-corners.z,
                         corners.z+corners.w-corners.x-corners.y);
    float2 normal=gradient+.5*across;
    float2 size=abs(normal);
    float slope=min(size.x,size.y)/max(.001,max(size.x,size.y));
    float alignment=dot(gradient,across);
    float support=smoothstep(.004,.038,alignment)*smoothstep(.12,.48,slope);
    [branch] if(support*strength<=.001)return c;
    normal/=max(.001,max(size.x,size.y));
    float2 tangent=float2(normal.y,-normal.x)*scale.xy;
    float3 u=pyramidAt(uv+.72*tangent,0.).rgb;
    float3 v=pyramidAt(uv-.72*tangent,0.).rgb;
    // Если линия окружена фоном с обеих сторон, это может быть буква.
    float range=max(size.x,size.y)*.5;
    float2 offset=scale.xy*normal*1.55;
    float2 ends=float2(luma(pyramidAt(uv-offset,0.).rgb),luma(pyramidAt(uv+offset,0.).rgb));
    float wide=smoothstep(.32,.88,(ends.y-ends.x)/max(.001,range));
    float stroke=min(abs(sides.x+sides.y-2.*luma(c)),abs(sides.z+sides.w-2.*luma(c)));
    float confidence=wide*support*(1.-smoothstep(.7,1.3,stroke/max(.001,range)));
    return lerp(c,.5*(u+v),confidence*saturate(strength*1.8));
}

#endif
)RSE"
