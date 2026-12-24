/**
 * Проверяет общий шейдер материалов на контексте WGL из shadow_test.
 * Пять контрольных образцов и нейтральный фон проверяют знаки отклика RGB.
 */
#pragma once
#include "../enhance/gl_surface.hpp"
#include <stdexcept>
#include <cstdio>

/// Считывает с GPU приращения каналов. Бросает исключение при потере селективности.
inline void checkResponse() {
    using namespace rse::surface;
    Functions gl{};
    if(!gl.load())throw std::runtime_error("GL functions unavailable");
    State guard(gl);
    const char* vs="#version 130\nvoid main(){gl_Position=gl_Vertex;}";
    const char* fs="#version 130\nfloat luma(vec3 c){return dot(c,vec3(.299,.587,.114));}\n"
#include "../enhance/material_response.inc"
    R"TEST(
    void main(){
        int i=int(gl_FragCoord.x);
        vec3 c=i==0?vec3(.65,.46,.38):i==1?vec3(.65):
               i==2?vec3(.15,.29,.62):i==3?vec3(.45,.58,.67):vec3(.46);
        float rough=(i==2||i==4)?1.0:0.0;
        vec3 broad=c-((i==1||i==3)?.13:0.0);
        gl_FragColor=vec4(.5+4.0*surfaceResponse(c,broad,luma(c),rough,.12,1.0,1.0),1.0);
    })TEST";
    auto program=gl.program();
    for(auto text:{vs,fs}){
        auto id=gl.create(text==vs?0x8B31:0x8B30);
        gl.source(id,1,&text,nullptr);
        gl.compile(id);
        gl.add(program,id);
        gl.erase(id);
    }
    gl.link(program);
    gl.use(program);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    quad();
    unsigned char p[6][4]{};
    glReadPixels(0,0,6,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
    gl.discard(program);
    for(auto& v:p)printf("RGB response %d %d %d\n",v[0],v[1],v[2]);
    if(glGetError() || p[0][0]<=p[0][2]+6 || p[1][0]<145 || p[2][2]<=p[2][0]+4 ||
       p[3][2]<=p[3][0]+6 || p[4][1]<140 || p[5][0]<126 || p[5][0]>129)
        throw std::runtime_error("Unexpected surface response");
}
