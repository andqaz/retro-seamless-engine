/**
 * Экранный BRDF Cook–Torrance для D3D11. Читает восстановленные нормали,
 * шероховатость и металличность из NeuralPass, уточняет рельеф в разрешении
 * кадра. Направление света оценивается по видимым источникам каждый кадр.
 */
R"RSE(
Texture2D normalMaterial : register(t9);
Texture2D lightDirection : register(t10);

// Возвращает приращение к уже освещённому изображению. Вычитаем отклик
// плоского диффузного основания, чтобы не освещать повторно весь кадр.
float3 materialLighting(float2 uv,float3 rgb,float4 axial,float4 corners,float4 flux){
    float4 field=lightDirection.SampleLevel(diffuseSampler,uv,0);
    float4 surface=normalMaterial.SampleLevel(diffuseSampler,uv,0);
    float2 gradient=axial.xz-axial.yw;
    float2 diag=float2(corners.x+corners.z-corners.y-corners.w,
                       corners.x+corners.y-corners.z-corners.w);
    float agreement=smoothstep(-.002,.004,dot(gradient,diag));
    float2 bump=(gradient+.34*diag)*(1.35+2.36*agreement);
    float3 n=normalize(float3((2.*surface.xy-1.)+bump,1.));
    float3 v=normalize(float3((.5-uv)*.78,1.));
    float3 l=normalize(float3((2.*field.xy-1.)*(.52+.94*field.w),.59));
    float3 h=normalize(l+v);
    float nl=saturate(dot(n,l)),nv=max(.05,dot(n,v));
    float nh=saturate(dot(n,h)),vh=saturate(dot(v,h));
    float rough=clamp(surface.z,.32,.94);
    float metal=saturate(surface.w);
    float a=rough*rough,a2=a*a;
    float d=nh*nh*(a2-1.)+1.;
    float distribution=a2/(3.14159265*d*d);
    float k=(rough+1.)*(rough+1.)*.125;
    float visibility=.25/(lerp(nv,1.,k)*lerp(nl,1.,k));
    float3 base=rgb*rgb;
    float3 f0=lerp(float3(.04,.04,.04),base,metal);
    float f=1.-vh;
    float3 fresnel=f0+(1.-f0)*f*f*f*f*f;
    float3 diffuse=(1.-fresnel)*(1.-metal)*base/3.14159265;
    float3 spec=distribution*visibility*fresnel;
    float3 incident=clamp(1.+(flux.rgb-luma(flux.rgb))*2.,.65,1.45);
    float power=field.z*(.54+.46*field.w)*(1.-flux.a);
    // Восстанавливаем энергию протяжённого источника на видимой стороне.
    // У заслонённых фрагментов сохраняем исходный уровень чёрного.
    float3 lamp=max(0.,flux.rgb-.025);
    float3 reflected=lamp*(diffuse*3.6+spec*.94)*nl;
    float3 change=incident*power*(diffuse*(nl-l.z)*7.2+spec*nl*.9)+reflected;
    change-=base*min(.32,flux.a*.56)*field.z;
    return sqrt(max(.0,base+clamp(change,-.46*base,1.06*base)))-rgb;
}
)RSE"
