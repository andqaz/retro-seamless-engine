/**
 * Детали скелетных моделей в координатах исходного атласа.
 * Оценивает ориентацию штрихов по тензору градиентов 5×5 и ограничивает
 * коррекцию локальным диапазоном. Не использует координаты глаз или костей.
 */
R"CHAR(
#ifdef RSE_WORLD_NET
vec4 characterDetail(float patchY[25],vec4 phases,vec3 color){
    vec3 tensor=vec3(0);
    float surround=0.0,mass=0.0;
    float low=0.0,high=0.0;
    for(int y=1;y<=3;++y)for(int x=1;x<=3;++x){
        int i=5*y+x;
        vec2 g=vec2(patchY[i+1]-patchY[i-1],patchY[i+5]-patchY[i-5]);
        float v=patchY[i];
        float w=1.0/(1.0+48.0*v*v);
        tensor+=w*vec3(g.x*g.x,g.y*g.y,g.x*g.y);
        surround+=w*v;
        mass+=w;
        high=max(high,v);
        low=min(low,v);
    }
    float power=tensor.x+tensor.y;
    float coherence=length(vec2(tensor.x-tensor.y,2.0*tensor.z))/(power+.002);
    float contour=smoothstep(.24,.86,coherence)*smoothstep(.003,.08,power);
    float warm=smoothstep(.018,.10,color.r-color.b)*smoothstep(-.02,.055,color.r-color.g);
    float hair=(1.0-warm)*smoothstep(.018,.17,power)*coherence;
    float fabric=(1.0-warm)*(1.0-hair);
    // Смягчаем одиночные пятна кожи, поддерживаем направленные складки
    // и пряди. Амплитуда ограничена, фаза деталей остаётся исходной.
    float gain=contour*(.68+.24*hair+.16*fabric);
    float band=clamp(-surround/mass,-.047,.047);
    float bias=band*(gain-.22*warm*(1.0-contour));
    vec4 detail=phases*(1.0+.22*contour+.11*hair)+bias;
    return clamp(detail,low-.009,high+.009);
}
#endif
)CHAR"
