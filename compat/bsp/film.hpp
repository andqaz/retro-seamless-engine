/**
 * Финальный проход для рендереров с доступным буфером цвета.
 * Пирамида яркости хранится на GPU, параметры контекста восстанавливаются
 * до SDL_GL_SwapWindow. Пропускает неподдерживаемые контексты.
 */
#pragma once
#include "pose.h"
#include "../enhance/core_state.hpp"

namespace rse::bsp {
class Film {
    HGLRC context{};
    coregl::Api gl{};
    GLuint program{},vao{},image{};
    GLint camera{},orb[4]{},tint[4]{};
    int width{},height{};
    bool init(){
        if(!gl.load())return false;
        const char* vertex=R"(#version 150 core
out vec2 uv;
void main(){
    uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(uv*2.-1.,0.,1.);
})";
        const char* fragment=
#include "scatter.inc"
        ;
        auto compile=[&](unsigned type,const char* src){
            GLuint obj=gl.create(type);
            gl.source(obj,1,&src,nullptr);
            gl.compile(obj);
            gl.add(program,obj);
            gl.erase(obj);
        };
        program=gl.program();
        compile(0x8B31,vertex);compile(0x8B30,fragment);
        gl.link(program);
        GLint linked{};
        gl.query(program,0x8B82,&linked);
        if(!linked){gl.discard(program);program=0;return false;}
        camera=gl.location(program,"camera");
        char pos[]="orb[0]",rgb[]="tint[0]";
        for(int i=0;i<4;i++){
            pos[4]=rgb[5]=char('0'+i);
            orb[i]=gl.location(program,pos);
            tint[i]=gl.location(program,rgb);
        }
        gl.arrays(1,&vao);
        glGenTextures(1,&image);
        return image && vao;
    }
public:
    /// Обрабатывает задний буфер без чтения пикселей на CPU.
    void draw(int w,int h){
        if(w<256 || h<192)return;
        if(context!=wglGetCurrentContext()){
            *this={};
            context=wglGetCurrentContext();
            if(!context || !init())return;
        }
        if(!program || !vao || !image)return;
        coregl::State guard(gl);
        gl.bind(surface::framebuffer,0);
        gl.active(surface::unit0);
        glBindTexture(GL_TEXTURE_2D,image);
        if(w!=width || h!=height){
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,0x813D,7);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            width=w;height=h;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
        gl.mips(GL_TEXTURE_2D);
        gl.use(program);
        RseOrb lights[4];
        float fov[2];
        int count=RseVolumes(lights,fov);
        gl.params(camera,fov[0],fov[1],float(count),0);
        for(int i=0;i<count;i++){
            auto& l=lights[i];
            gl.params(orb[i],l.x,l.y,l.z,l.strength);
            gl.params(tint[i],l.r,l.g,l.b,1);
        }
        gl.array(vao);
        gl.integer(gl.location(program,"sourceImage"),0);
        glViewport(0,0,w,h);
        glDrawArrays(GL_TRIANGLES,0,3);
    }
};
}