/**
 * Однократная загрузка полноцветных атласов в OpenGL из копии модели.
 * Вызывается при регистрации текстур Studio. Содержимое заголовка
 * используется только внутри вызова. Контекст и состояние распаковки
 * принадлежат игре, поэтому нестандартные режимы остаются без изменений.
 */
#pragma once
#include <windows.h>
#include <gl/GL.h>
#include <cstdint>

namespace rse::material {
/// Проверяет формат и размеры и восстанавливает привязку и выравнивание после передачи RGB.
inline bool uploadAtlas(unsigned id,unsigned w,unsigned h,const unsigned char* rgb,
                        void (WINAPI *generate)(GLenum)){
    if(!generate || !rgb || !glIsTexture(id))return false;
    constexpr GLenum unpackBuffer=0x88EF;
    GLint value=0;
    for(GLenum key:{unpackBuffer,GLenum(GL_UNPACK_ROW_LENGTH),GLenum(GL_UNPACK_SKIP_ROWS),GLenum(GL_UNPACK_SKIP_PIXELS)}){
        glGetIntegerv(key,&value);
        if(value)return false;
    }
    GLint previous=0,alignment=0,format=0,width=0,height=0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
    glBindTexture(GL_TEXTURE_2D,id);
    glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
    if(format==GL_RGBA8 || format==GL_RGB8){
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,GLsizei(w),GLsizei(h),0,GL_RGB,GL_UNSIGNED_BYTE,rgb);
        glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&height);
        if(width==int(w) && height==int(h))generate(GL_TEXTURE_2D);
    }
    glBindTexture(GL_TEXTURE_2D,GLuint(previous));
    return width==int(w) && height==int(h);
}
}
