/**
 * Завершение освещения в SDR. Общая кривая для каналов сохраняет оттенок.
 * Нулевой вес оставляет исходный кадр, тени и блики ограничены плавно.
 */
R"FIN(
vec3 finishLight(vec3 rgb,float weight){
    float y=luma(rgb);
    float peak=max(rgb.r,max(rgb.g,rgb.b));
    float middle=smoothstep(.028,.19,y)*(1.0-smoothstep(.64,.96,peak));
    float gain=clamp((y-.30)*.25,-.045,.075);
    vec3 graded=rgb*(1.0+middle*gain);
    // Сжимаем только верхний участок, без отсечения отдельных каналов.
    float excess=max(peak-.84,0.0);
    float shoulder=excess*excess/(.42+excess);
    graded*=1.0-shoulder/max(peak,.001);
    return mix(rgb,graded,clamp(weight,0.0,1.0));
}
)FIN"
