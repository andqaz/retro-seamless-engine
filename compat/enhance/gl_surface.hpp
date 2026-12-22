/**
 * Общие операции совместимых проходов OpenGL. Восстанавливают
 * пользовательские буферы и программу после маски и обработки материалов.
 */
#pragma once
#include <windows.h>
#include <gl/GL.h>
#include <cstdint>
#include <initializer_list>
namespace rse::surface {
constexpr GLenum framebuffer=0x8D40,readTarget=0x8CA8,drawTarget=0x8CA9;
constexpr GLenum color=0x8CE0,depth=0x8D00,ready=0x8CD5,unit0=0x84C0;
template<typename T> bool resolve(T& fn,const char* name) {
    auto address=wglGetProcAddress(name);
    if(uintptr_t(address)<=3 || uintptr_t(address)==UINTPTR_MAX)return false;
    fn=reinterpret_cast<T>(address);
    return true;
}
struct Functions {
    void (WINAPI *active)(GLenum);
    void (WINAPI *gen)(GLsizei,GLuint*);
    void (WINAPI *remove)(GLsizei,const GLuint*);
    void (WINAPI *bind)(GLenum,GLuint);
    void (WINAPI *attach)(GLenum,GLenum,GLenum,GLuint,GLint);
    GLenum (WINAPI *status)(GLenum);
    void (WINAPI *blit)(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum);
    GLuint (WINAPI *create)(GLenum);
    GLuint (WINAPI *program)();
    void (WINAPI *source)(GLuint,GLsizei,const char* const*,const GLint*);
    void (WINAPI *compile)(GLuint);
    void (WINAPI *add)(GLuint,GLuint);
    void (WINAPI *link)(GLuint);
    void (WINAPI *erase)(GLuint);
    void (WINAPI *discard)(GLuint);
    void (WINAPI *query)(GLuint,GLenum,GLint*);
    void (WINAPI *use)(GLuint);
    GLint (WINAPI *location)(GLuint,const char*);
    void (WINAPI *integer)(GLint,GLint);
    void (WINAPI *vector)(GLint,float,float);
    bool load() {
        return resolve(active,"glActiveTexture") && resolve(gen,"glGenFramebuffers")
            && resolve(remove,"glDeleteFramebuffers") && resolve(bind,"glBindFramebuffer")
            && resolve(attach,"glFramebufferTexture2D") && resolve(status,"glCheckFramebufferStatus")
            && resolve(blit,"glBlitFramebuffer") && resolve(create,"glCreateShader")
            && resolve(program,"glCreateProgram") && resolve(source,"glShaderSource")
            && resolve(compile,"glCompileShader") && resolve(add,"glAttachShader")
            && resolve(link,"glLinkProgram") && resolve(erase,"glDeleteShader")
            && resolve(discard,"glDeleteProgram") && resolve(query,"glGetProgramiv")
            && resolve(use,"glUseProgram") && resolve(location,"glGetUniformLocation")
            && resolve(integer,"glUniform1i") && resolve(vector,"glUniform2f");
    }
};
// glPushAttrib не сохраняет отдельные привязки FBO и программ.
struct State {
    Functions& gl;
    GLint draw{},read{},shader{},unit{};
    explicit State(Functions& api):gl(api) {
        glGetIntegerv(0x8CA6,&draw);
        glGetIntegerv(0x8CAA,&read);
        glGetIntegerv(0x8B8D,&shader);
        glGetIntegerv(0x84E0,&unit);
        glPushAttrib(GL_ALL_ATTRIB_BITS);
    }
    ~State() {
        gl.bind(drawTarget,draw);
        gl.bind(readTarget,read);
        gl.use(shader);
        glPopAttrib();
        gl.active(unit);
    }
};
inline void quad() {
    glBegin(GL_TRIANGLE_STRIP);
    glTexCoord2f(0,0);glVertex2f(-1,-1);
    glTexCoord2f(1,0);glVertex2f(1,-1);
    glTexCoord2f(0,1);glVertex2f(-1,1);
    glTexCoord2f(1,1);glVertex2f(1,1);
    glEnd();
}
}
