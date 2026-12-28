/**
 * Дополнительный проход GoldSrc над видимыми статическими дугами.
 * Координаты исходной поверхности передаются отдельно от новой сетки.
 * Глубина результата доступна последующим проходам света и теней.
 */
#pragma once
#include "../enhance/gl_surface.hpp"
#include "brush_curves.hpp"
namespace rse::studio {
class BrushPass {
    HGLRC context{};
    surface::Functions gl{};
    GLuint program{},target{},images[2]{};
    int width{},height{};
    bool init(){
        if(!gl.load())return false;
        const char* vertex="#version 120\nvarying vec4 original,adjacent;varying float blend;void main(){original=gl_ModelViewProjectionMatrix*vec4(gl_MultiTexCoord0.xyz,1.);adjacent=gl_ModelViewProjectionMatrix*vec4(gl_Normal,1.);blend=gl_MultiTexCoord0.w;gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;}";
        const char* fragment=
#include "brush_project.inc"
        ;
        program=gl.program();
        for(auto src:{vertex,fragment}){
            GLuint part=gl.create(src==vertex?0x8B31:0x8B30);
            gl.source(part,1,&src,nullptr);
            gl.compile(part);
            gl.add(program,part);
            gl.erase(part);
        }
        gl.link(program);
        GLint linked{};
        gl.query(program,0x8B82,&linked);
        if(!linked){gl.discard(program);program=0;return false;}
        gl.gen(1,&target);
        glGenTextures(2,images);
        return true;
    }
    bool capture(int w,int h,GLint source){
        using namespace surface;
        gl.bind(framebuffer,target);
        for(int i=0;i<2;i++){
            gl.active(unit0+i);
            glBindTexture(GL_TEXTURE_2D,images[i]);
            if(width==w && height==h)continue;
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,i?GL_NEAREST:GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
            glTexImage2D(GL_TEXTURE_2D,0,i?0x81A6:0x8058,w,h,0,i?GL_DEPTH_COMPONENT:GL_RGBA,i?GL_UNSIGNED_INT:GL_UNSIGNED_BYTE,nullptr);
            gl.attach(framebuffer,i?depth:color,GL_TEXTURE_2D,images[i],0);
        }
        if(gl.status(framebuffer)!=ready)return false;
        width=w;height=h;
        gl.bind(readTarget,source);
        gl.blit(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT,GL_NEAREST);
        gl.bind(framebuffer,source);
        gl.active(unit0);
        return true;
    }
public:
    /// Удаляет только ресурсы текущего контекста при завершении клиента.
    void release(){
        if(context && context==wglGetCurrentContext() && program){
            gl.remove(1,&target);
            glDeleteTextures(2,images);
            gl.discard(program);
        }
        *this={};
    }
    /// Отрисовывает дуги до проекции теней. При отсутствии FBO сохраняет исходный кадр.
    void draw(const std::vector<bsp::ArcPatch>& patches,float strength){
        using namespace surface;
        if((patches.empty() && bsp::motion.visible.empty()) || strength<=0 || !wglGetCurrentContext())return;
        if(context!=wglGetCurrentContext()){
            release();
            context=wglGetCurrentContext();
            if(!init()){mode("BrushProgram",0,0,E_FAIL);return;}
        }
        if(!program)return;
        GLint rect[4]{},bits{};
        glGetIntegerv(GL_VIEWPORT,rect);
        glGetIntegerv(GL_DEPTH_BITS,&bits);
        if(bits!=24 || rect[0] || rect[1] || rect[2]<320 || rect[3]<200)return;
        GLfloat m[16]{};
        glGetFloatv(GL_MODELVIEW_MATRIX,m);
        bool started=false;
        State state(gl);
        for(const auto* batch:{&patches,static_cast<const std::vector<bsp::ArcPatch>*>(&bsp::motion.visible)})for(const auto& f:*batch){
            auto center=(f.a+f.b+f.span+f.taper*.5f)*.5f;
            float distance=-(m[2]*center.x+m[6]*center.y+m[10]*center.z+m[14]);
            float reach=.5f*(std::sqrt(dot(f.span,f.span))+std::sqrt(dot(f.a-f.b,f.a-f.b)));
            if(distance+reach<1 || distance-reach>std::min(1100.f,f.rise*float(rect[3])*2.f))continue;
            float side=m[0]*center.x+m[4]*center.y+m[8]*center.z+m[12];
            if(std::abs(side)>2.f*distance+3.f*reach)continue;
            if(!started){
                for(auto flag:{GL_ALPHA_TEST,GL_SCISSOR_TEST,GL_BLEND,GL_CULL_FACE,GL_STENCIL_TEST,GL_FOG,GL_POLYGON_OFFSET_FILL})glDisable(flag);
                if(!capture(rect[2],rect[3],state.draw))return;
                gl.use(program);
                gl.integer(gl.location(program,"scene"),0);
                gl.integer(gl.location(program,"geometry"),1);
                glEnable(GL_DEPTH_TEST);
                glDepthFunc(GL_LESS);
                glDepthMask(GL_TRUE);
                glColorMask(1,1,1,0);
                started=true;
            }
            auto chord=f.b-f.a;
            float widthUnits=std::sqrt(dot(chord,chord));
            bool ring=f.left>0;
            int steps=ring?12:6;
            glBegin(GL_TRIANGLE_STRIP);
            for(int i=0;i<=steps;++i){
                float t=float(i)/steps;
                float lift=4*f.rise;
                if(ring){
                    // Касательные соседних дуг совпадают и на восьмиугольниках
                    // с чередующимся шагом, характерных для сетки редактора.
                    auto slope=[](float c){return std::sqrt((1-c)/(1+c));};
                    lift=widthUnits*((1-t)*slope(f.left)+t*slope(f.right));
                }
                auto shift=f.normal*((t*(1-t)*lift+(ring?.002f:0.f))*strength);
                for(int j=0;j<2;j++){
                    auto p=f.a+chord*t+(f.span+f.taper*t)*float(j);
                    auto q=p+shift*(1.f+float(j)*dot(f.taper,chord)/dot(chord,chord));
                    auto sample=p;
                    float weight=0;
                    if(ring){
                        bool left=t<.5f;
                        float c=left?f.left:f.right;
                        auto tangent=chord*(left?-c:c)-f.normal*(widthUnits*std::sqrt(1-c*c));
                        sample=(left?f.a:f.b)+f.span*float(j)+tangent*(.035f+.35f*std::min(t,1.f-t));
                        float edge=std::abs(2*t-1);
                        weight=.5f*edge*edge*(3-2*edge)*strength;
                    }
                    // Совместимый профиль OpenGL передаёт вторую позицию
                    // через свободный атрибут нормали этого прохода.
                    glNormal3f(sample.x,sample.y,sample.z);
                    glTexCoord4f(p.x,p.y,p.z,weight);
                    glVertex3f(q.x,q.y,q.z);
                }
            }
            glEnd();
        }
    }
};
inline thread_local BrushPass brushPass;
}
