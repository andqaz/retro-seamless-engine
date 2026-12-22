/**
 * Накопление теней в отдельном кадровом буфере WGL.
 * Буфер цвета игры не читается на CPU. Одна копия глубины и два
 * прохода выполняются на группу проекций, независимо от числа частей.
 */
#define NOMINMAX
#include "projection_mask.hpp"
#include <algorithm>
#include "gl_surface.hpp"

namespace rse::shadow {
namespace {
using namespace rse::surface;
struct Pass {
    HGLRC owner{};
    Functions gl{};
    GLuint program{},fb[2]{},tex[3]{};
    int w{},h{};
    bool pending{};
    bool init() {
        if(!gl.load())return false;
        const char* vertex="#version 120\nvoid main(){gl_Position=gl_Vertex;gl_TexCoord[0]=gl_MultiTexCoord0;}";
        const char* fragment=
#include "projection_shader.inc"
        ;
        program=gl.program();
        for(auto source:{vertex,fragment}) {
            auto shader=gl.create(source==vertex?0x8B31:0x8B30);
            gl.source(shader,1,&source,nullptr);
            gl.compile(shader);
            gl.add(program,shader);
            gl.erase(shader);
        }
        gl.link(program);
        GLint linked{};
        gl.query(program,0x8B82,&linked);
        if(!linked){gl.discard(program);program=0;return false;}
        gl.gen(2,fb);
        glGenTextures(3,tex);
        return true;
    }
    bool resize(int width,int height) {
        if(w==width && h==height)return true;
        pending=false;
        w=h=0;
        gl.active(unit0);
        for(int i=0;i<3;i++) {
            glBindTexture(GL_TEXTURE_2D,tex[i]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            glTexImage2D(GL_TEXTURE_2D,0,i==2?0x81A6:0x8229,width,height,0,
                         i==2?GL_DEPTH_COMPONENT:GL_RED,i==2?GL_UNSIGNED_INT:GL_UNSIGNED_BYTE,nullptr);
        }
        for(int i=0;i<2;i++) {
            gl.bind(framebuffer,fb[i]);
            gl.attach(framebuffer,color,GL_TEXTURE_2D,tex[i],0);
            if(!i)gl.attach(framebuffer,depth,GL_TEXTURE_2D,tex[2],0);
            if(gl.status(framebuffer)!=ready)return false;
        }
        w=width;h=height;
        return true;
    }
};
thread_local Pass pass;


}

bool submit(void (*draw)(void*),void* args) {
    auto ctx=wglGetCurrentContext();
    if(!ctx || !draw)return false;
    auto& p=pass;
    if(p.owner!=ctx) {
        p={};
        p.owner=ctx;
        if(!p.init())return false;
    }
    if(!p.program)return false;
    GLint vp[4]{},bits{};
    glGetIntegerv(GL_VIEWPORT,vp);
    glGetIntegerv(GL_DEPTH_BITS,&bits);
    if(bits!=24 || vp[0] || vp[1] || vp[2]<64 || vp[3]<64)return false;
    auto& gl=p.gl;
    State state(gl);
    if(!p.resize(vp[2],vp[3]))return false;
    gl.bind(drawTarget,p.fb[0]);
    gl.bind(readTarget,state.draw);
    if(!p.pending) {
        glDisable(GL_SCISSOR_TEST);
        glColorMask(1,1,1,1);
        glClearColor(1,1,1,1);
        glClear(GL_COLOR_BUFFER_BIT);
        gl.blit(0,0,p.w,p.h,0,0,p.w,p.h,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
    }
    gl.active(state.unit);
    draw(args);
    p.pending=true;
    return true;
}
void composite(bool split) {
    auto& p=pass;
    if(!p.pending || p.owner!=wglGetCurrentContext())return;
    p.pending=false;
    auto& gl=p.gl;
    State state(gl);
    glViewport(0,0,p.w,p.h);
    for(auto flag:{GL_DEPTH_TEST,GL_ALPHA_TEST,GL_SCISSOR_TEST,GL_BLEND,GL_CULL_FACE,
                   GL_STENCIL_TEST,GL_COLOR_LOGIC_OP,GL_FOG,GL_POLYGON_OFFSET_FILL})glDisable(flag);
    glColorMask(1,1,1,0);
    glDepthMask(GL_FALSE);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    gl.use(p.program);
    gl.vector(gl.location(p.program,"inverseSize"),1.f/p.w,1.f/p.h);
    gl.integer(gl.location(p.program,"mask"),0);
    gl.integer(gl.location(p.program,"sceneZ"),1);
    gl.active(unit0+1);
    glBindTexture(GL_TEXTURE_2D,p.tex[2]);
    gl.active(unit0);
    gl.bind(framebuffer,p.fb[1]);
    glBindTexture(GL_TEXTURE_2D,p.tex[0]);
    const float radius=std::clamp(p.h/430.f,0.8f,3.6f);
    auto step=gl.location(p.program,"stepUV"),vertical=gl.location(p.program,"vertical");
    gl.vector(step,radius/p.w,0);
    gl.integer(vertical,0);
    quad();
    gl.bind(framebuffer,state.draw);
    glBindTexture(GL_TEXTURE_2D,p.tex[1]);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO,GL_SRC_COLOR);
    gl.vector(step,0,radius/p.h);
    // Сохраняем полную маску для выборок на границе и ограничиваем
    // только запись в буфер игры. State восстановит область отсечения.
    if(split){
        glEnable(GL_SCISSOR_TEST);
        glScissor(p.w/2,0,p.w-p.w/2,p.h);
    }
    gl.integer(vertical,1);
    quad();
}
void release() {
    if(pass.owner==wglGetCurrentContext() && pass.program) {
        pass.gl.remove(2,pass.fb);
        glDeleteTextures(3,pass.tex);
        pass.gl.discard(pass.program);
    }
    pass={};
}
}
