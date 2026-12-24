/**
 * Обработка полных загрузок RGBA8 через SDL и совместимый OpenGL.
 * Оставляет загрузки из PBO, нестандартные шаги и частичные обновления драйверу.
 */
#pragma once
#include "texture_material.hpp"
#include "settings.hpp"
#include "../frame_clock.hpp"
namespace rse::maps {
/// Сохраняет ABI glTexImage2D, исходный указатель и параметры распаковки.
inline void WINAPI upload(GLenum target,GLint level,GLint internal,GLsizei w,GLsizei h,GLint border,
                          GLenum format,GLenum type,const void* data){
    Image copy;
    if(enhance::textureCache() && data && target==GL_TEXTURE_2D && !border &&
       (format==GL_RGBA || format==0x80e1) && type==GL_UNSIGNED_BYTE &&
       w>=16 && h>=16 && w<=1024 && h<=1024 && !(w%4) && !(h%4)){
        GLint buffer{},stride{},rows{},cols{};
        auto version=glGetString(GL_VERSION);
        if(version && version[0]>='2'){
            glGetIntegerv(0x88ef,&buffer);
            glGetIntegerv(GL_UNPACK_ROW_LENGTH,&stride);
            glGetIntegerv(GL_UNPACK_SKIP_ROWS,&rows);
            glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&cols);
            if(!buffer && !rows && !cols && (!stride || stride==w)){
                try{
                    copy.resize(w*h);
                    std::memcpy(copy.data(),data,copy.size()*4);
                    bake(copy,w,h);
                    data=copy.data();
                    static thread_local unsigned count{};
                    if(!level)++count;
                    if(!level && (count & (count-1))==0)mode("MapGL",count,w,S_OK);
                }catch(const std::bad_alloc&){mode("MapGL",w,h,E_OUTOFMEMORY);}
            }
        }
    }
    glTexImage2D(target,level,internal,w,h,border,format,type,data);
}
}
