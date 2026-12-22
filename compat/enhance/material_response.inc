/**
 * Мягкая классификация материала по цветности, фактуре и форме блика.
 * Общая для GLSL и HLSL. Неуверенные оценки сохраняют исходный цвет.
 */
R"MAT(
vec3 surfaceResponse(vec3 c,vec3 broad,float fine,float rough,float relief,
                     float energy,float glow) {
    float y=luma(c);
    float saturation=(max(c.r,max(c.g,c.b))-min(c.r,min(c.g,c.b)))/max(.10,y);
    float neutral=1.0-smoothstep(.09,.42,saturation);
    float warm=smoothstep(.035,.18,(c.r-c.g)/max(y,.1))*
               smoothstep(-.035,.09,c.g-c.b)*(1.0-smoothstep(.58,.96,saturation));
    float highlight=smoothstep(.016,.12,y-luma(broad));
    float gloss=highlight*(1.0-.74*rough);
    float skin=warm*(1.0-rough);
    float glass=smoothstep(.025,.17,c.b-c.r)*(1.0-smoothstep(.42,.93,saturation))*gloss;
    float metal=neutral*gloss;
    float cloth=(1.0-neutral)*(1.0-warm)*(1.0-gloss)*smoothstep(.06,.44,rough);
    float stone=neutral*rough*(1.0-gloss);
    float diffuse=clamp(relief,-.13,.13);
    vec3 scatter=vec3(.042,.018,.012)*skin*(1.0-y);
    vec3 sheen=vec3(.068,.091,.115)*glass+vec3(.105,.103,.098)*metal;
    vec3 weave=cloth*(.21*diffuse-.022*highlight)*c;
    vec3 mineral=stone*(.24*diffuse+.31*clamp(y-fine,-.06,.06))*vec3(.94,.96,1.0);
    return (scatter+weave+mineral)*energy+sheen*glow*(1.0-y);
}
)MAT"