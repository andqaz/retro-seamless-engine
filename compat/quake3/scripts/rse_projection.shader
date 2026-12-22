// Материал проекции MD3 для локального профиля RSE.
// Мультипликативное смешивание сохраняет фактуру пола под силуэтом.
// Слабое затемнение учитывает перекрытия частей анимированной модели.
projectionShadow
{
    polygonOffset
    deformVertexes projectionShadow
    {
        map $whiteimage
        blendFunc GL_ZERO GL_ONE_MINUS_SRC_COLOR
        rgbGen const ( 0.22 0.21 0.19 )
    }
}
