/**
 * Свет по глубине для OpenGL Core. Копирует цвет и Z раздельно, поскольку
 * Ironwail выводит интерфейс в другой FBO. Разрешение MSAA выполняет GPU.
 */
#pragma once
#include "core_state.hpp"
#include "settings.hpp"
#include <cstdio>

namespace rse::coregl {
constexpr char vertex[]=R"(
#version 150 core
out vec2 uv;
void main(){
    uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(uv*2.-1.,0.,1.);
}
)";
constexpr char fragment[]=R"(
#version 150 core
in vec2 uv;
out vec4 outputColor;
uniform sampler2D frame;
uniform vec4 scale,options;
#define RSE_DEPTH
#define RSE_PYRAMID
#define sampleAt(p) texture(frame,p)
#define pyramidAt(p,l) textureLod(frame,p,l)
#define texture2D(s,p) mix(texture(s,p),vec4(1.0)-texture(s,p),options.x)
float luma(vec3 c){return dot(c,vec3(.299,.587,.114));}
)"
#include "incident.inc"
#include "geometry.inc"
#include "finish_light.inc"
#include "opposed_light.inc"
#include "depth_lighting.inc"
"void main(){outputColor=depthLighting(uv);}";

/// Объекты создаются один раз на контекст, при смене разрешения меняется только хранилище.
class Pass {
    Api gl{};
    HGLRC context{};
    GLuint program{},vao{},target{},textures[2]{};
    int width{},height{};
    bool ready{};
    bool init(){
        if(!gl.load())return false;
        const char* vs=vertex;
        const char* ps=fragment;
        GLuint v=gl.create(0x8B31),f=gl.create(0x8B30);
        gl.source(v,1,&vs,nullptr);
        gl.source(f,1,&ps,nullptr);
        gl.compile(v);
        gl.compile(f);
        program=gl.program();
        gl.add(program,v);
        gl.add(program,f);
        gl.link(program);
        gl.erase(v);
        gl.erase(f);
        GLint valid{};
        gl.query(program,0x8B82,&valid);
        if(!valid){gl.discard(program);return false;}
        gl.arrays(1,&vao);
        gl.gen(1,&target);
        glGenTextures(2,textures);
        return vao && target && textures[0] && textures[1];
    }
    bool bindImages(int w,int h){
        using namespace surface;
        gl.bind(drawTarget,target);
        for(int i=0;i<2;++i){
            gl.active(unit0+i);
            glBindTexture(GL_TEXTURE_2D,textures[i]);
            if(width==w && height==h)continue;
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i?GL_NEAREST:GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,0x813D,i?0:7);
            glTexImage2D(GL_TEXTURE_2D,0,i?0x88F0:GL_RGBA8,w,h,0,i?0x84F9:GL_RGBA,i?0x84FA:GL_UNSIGNED_BYTE,nullptr);
            gl.attach(drawTarget,i?0x821A:color,GL_TEXTURE_2D,textures[i],0);
        }
        if(gl.status(drawTarget)!=surface::ready)return false;
        width=w;height=h;
        return true;
    }
public:
    /// Читает указанный игровой FBO. При неподходящей глубине пропускает проход.
    void draw(GLuint scene,bool reversed,int w,int h){
        using namespace surface;
        if(w<128 || h<128 || !wglGetCurrentContext())return;
        if(context!=wglGetCurrentContext()){
            *this={};
            context=wglGetCurrentContext();
            ready=init();
        }
        if(!ready)return;
        State guard(gl);
        gl.bind(readTarget,scene);
        GLint bits{};
        gl.attachment(readTarget,scene?depth:GL_DEPTH,0x8216,&bits);
        if(bits!=24 || !bindImages(w,h))return;
        gl.blit(0,0,w,h,0,0,w,h,GL_DEPTH_BUFFER_BIT,GL_NEAREST);
        gl.bind(readTarget,0);
        gl.blit(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        gl.bind(drawTarget,0);
        gl.active(unit0);
        gl.mips(GL_TEXTURE_2D);
        gl.use(program);
        gl.array(vao);
        gl.integer(gl.location(program,"frame"),0);
        gl.integer(gl.location(program,"sceneDepth"),1);
        gl.integer(gl.location(program,"haveDepth"),1);
        gl.params(gl.location(program,"scale"),1.f/w,1.f/h,enhance::settings().light,0.f);
        static const bool diagnostic=GetEnvironmentVariableA("RSE_DEPTH_VIEW",nullptr,0)>0;
        const bool view=diagnostic && GetFileAttributesW(L"rse-depth.request")!=INVALID_FILE_ATTRIBUTES;
        gl.params(gl.location(program,"options"),reversed?1.f:0.f,1.4f,0.f,view?1.f:0.f);
        glViewport(0,0,w,h);
        glDrawArrays(GL_TRIANGLES,0,3);
    }
};
}
