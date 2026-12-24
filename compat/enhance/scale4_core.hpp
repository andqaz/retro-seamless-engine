/**
 * Расширение непрозрачных карт OpenGL Core перед генерацией mip-цепочки.
 * SDL-адаптер вызывает его до фиксации дескриптора или построения mip.
 * Бюджет ограничивает дополнительную память и задержку при загрузке.
 */
#pragma once
#include "texture_scale4.hpp"

namespace rse::scale4 {
using Generate = void (WINAPI *)(GLenum);

/// Заменяет только изменяемый базовый уровень. Вызывающий перестраивает mip.
inline bool enlargeBound(){
    constexpr GLenum target=GL_TEXTURE_2D;
    if(!enhance::textureCache() || !enhance::upscaleEnabled())return false;
    GLint w{},h{},format{},value{};
    glGetTexLevelParameteriv(target,0,GL_TEXTURE_WIDTH,&w);
    glGetTexLevelParameteriv(target,0,GL_TEXTURE_HEIGHT,&h);
    if(w<32 || h<32 || w>256 || h>256 || (w&(w-1)) || (h&(h-1)))return false;
    glGetTexLevelParameteriv(target,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
    if(format!=GL_RGBA8 && format!=GL_RGB8 && format!=GL_RGB && format!=GL_RGBA)return false;
    static thread_local HGLRC previous{};
    static thread_local unsigned used{};
    auto context=wglGetCurrentContext();
    if(context!=previous){used=0;previous=context;}
    const unsigned bytes=unsigned(w*h)*88;
    if(used+bytes>128u*1024*1024)return false;
    GLint major{},minor{};
    glGetIntegerv(0x821B,&major);
    glGetIntegerv(0x821C,&minor);
    if(major>4 || (major==4 && minor>=2)){
        glGetTexParameteriv(target,0x912F,&value);
        if(value)return false;
    }
    for(GLenum key:{0x88ED,0x88EF,GL_PACK_ROW_LENGTH,GL_UNPACK_ROW_LENGTH,GL_PACK_SKIP_ROWS,
                    GL_UNPACK_SKIP_ROWS,GL_PACK_SKIP_PIXELS,GL_UNPACK_SKIP_PIXELS}){
        glGetIntegerv(key,&value);
        if(value)return false;
    }
    const bool cnn=enhance::surfaceCNN();
    try{
        std::vector<unsigned> src(w*h);
        glGetTexImage(target,0,GL_RGBA,GL_UNSIGNED_BYTE,src.data());
        for(auto pixel:src)if(pixel>>24!=255)return false;
        GLint wrapS{},wrapT{};
        glGetTexParameteriv(target,GL_TEXTURE_WRAP_S,&wrapS);
        glGetTexParameteriv(target,GL_TEXTURE_WRAP_T,&wrapT);
        auto dst=expand(src,w,h,false,cnn && wrapS==GL_REPEAT && wrapT==GL_REPEAT,cnn,enhance::texturesOnly);
        if(dst.empty())return false;
        glTexImage2D(target,0,format,w*4,h*4,0,GL_RGBA,GL_UNSIGNED_BYTE,dst.data());
        glGetTexLevelParameteriv(target,0,GL_TEXTURE_WIDTH,&value);
        if(value!=4*w)return false;
        used+=bytes;
        mode(cnn?"SurfaceCNN":"Scale4Core",4*w,4*h,S_OK);
        return true;
    }catch(const std::bad_alloc&){mode(cnn?"SurfaceCNN":"Scale4Core",w,h,E_OUTOFMEMORY);return false;}
}
}
