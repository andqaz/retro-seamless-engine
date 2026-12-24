/**
 * Снимок состояния OpenGL Core перед отрисовкой полноэкранного треугольника.
 * Возвращает SDL привязки текстур, буферов и флаги исходного рендера.
 */
#pragma once
#include "gl_surface.hpp"

namespace rse::coregl {
/// API профиля Core без устаревших glBegin и стека атрибутов.
struct Api:surface::Functions {
    void (WINAPI *arrays)(GLsizei,GLuint*){};
    void (WINAPI *array)(GLuint){};
    void (WINAPI *mips)(GLenum){};
    void (WINAPI *params)(GLint,float,float,float,float){};
    void (WINAPI *attachment)(GLenum,GLenum,GLenum,GLint*){};
    bool load(){
        using surface::resolve;
        return Functions::load() && resolve(arrays,"glGenVertexArrays") &&
            resolve(array,"glBindVertexArray") && resolve(mips,"glGenerateMipmap") &&
            resolve(params,"glUniform4f") && resolve(attachment,"glGetFramebufferAttachmentParameteriv");
    }
};

/// Область действия ограничена активным контекстом на потоке SDL.
struct State {
    Api& gl;
    GLint unit{},textures[2]{},read{},draw{},program{},vao{},viewport[4]{};
    GLboolean mask[4]{},enabled[6]{};
    static constexpr GLenum flags[]={GL_BLEND,GL_DEPTH_TEST,GL_STENCIL_TEST,GL_CULL_FACE,GL_SCISSOR_TEST,0x8DB9};
    explicit State(Api& api):gl(api) {
        glGetIntegerv(0x84E0,&unit);
        glGetIntegerv(0x8CA6,&draw);
        glGetIntegerv(0x8CAA,&read);
        glGetIntegerv(0x8B8D,&program);
        glGetIntegerv(0x85B5,&vao);
        glGetIntegerv(GL_VIEWPORT,viewport);
        glGetBooleanv(GL_COLOR_WRITEMASK,mask);
        for(int i=0;i<2;++i){
            gl.active(surface::unit0+i);
            glGetIntegerv(GL_TEXTURE_BINDING_2D,textures+i);
        }
        for(int i=0;i<6;++i){
            enabled[i]=glIsEnabled(flags[i]);
            glDisable(flags[i]);
        }
        glColorMask(1,1,1,1);
    }
    ~State(){
        gl.bind(surface::readTarget,read);
        gl.bind(surface::drawTarget,draw);
        gl.use(program);
        gl.array(vao);
        glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
        glColorMask(mask[0],mask[1],mask[2],mask[3]);
        for(int i=0;i<6;++i)if(enabled[i])glEnable(flags[i]);
        for(int i=0;i<2;++i){
            gl.active(surface::unit0+i);
            glBindTexture(GL_TEXTURE_2D,textures[i]);
        }
        gl.active(unit);
    }
};
}
