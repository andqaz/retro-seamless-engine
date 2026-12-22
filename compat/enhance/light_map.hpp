/**
 * Карта теней сцены для совместимого OpenGL.
 * Объединяет статическую геометрию и видимые выборки D24 на GPU. Не требует чтения кадров процессором.
 * Объекты живут в контексте прохода Enhance, размер карты ограничен.
 */
#pragma once
#include "gl_surface.hpp"

namespace rse::enhance::gl {
/// Создаёт карту один раз на контекст и обновляет её по разрешённой глубине сцены.
struct LightMap {
    surface::Functions api{};
    GLuint fbo{},texture{},shader{},emptyArray{};
    void (WINAPI *bindArray)(GLuint){};
    bool attempted{};
    // Фиксированный верхний свет. Координаты источника не зависят от списка
    // персонажей, их анимации и порядка вывода моделей.
    static constexpr float slopeX=.41f,slopeY=-.36f;
    /// Обе стадии используют одинаковое направление на всём протяжении кадра.
    void direction(GLuint program) const {
        api.vector(api.location(program,"lightSlope"),slopeX,slopeY);
    }
    static constexpr int extent=768;
    bool init() {
        attempted=true;
        void (WINAPI *genArrays)(GLsizei,GLuint*){};
        if(!surface::resolve(genArrays,"glGenVertexArrays") ||
           !surface::resolve(bindArray,"glBindVertexArray"))return false;
        genArrays(1,&emptyArray);
        if(!emptyArray)return false;
        const char* vs="#version 130\n"
#include "light_space.inc"
        R"MAP(
        uniform sampler2D scene;
        uniform int stride,staticPass;
        // Стена, продолжающаяся за границей экрана, давала ложную полосу
        // длиной до верхнего края кадра. Исключаем только плоские отвесные
        // участки из экранного прохода. Геометрия BSP остаётся полной.
        bool upright(ivec2 px,ivec2 size,float z){
            if(any(lessThan(px,ivec2(5))) || any(greaterThanEqual(px,size-5)))return true;
            vec2 dd=vec2(texelFetch(scene,px+ivec2(5,0),0).r,texelFetch(scene,px+ivec2(0,5),0).r)-z;
            vec2 back=vec2(texelFetch(scene,px-ivec2(5,0),0).r,texelFetch(scene,px-ivec2(0,5),0).r)-z;
            if(length(dd+back)>max(0.000002,.00015*(1.0-z)))return false;
            vec2 plane=-dd*vec2(size)*.2;
            vec2 uv=(vec2(px)+.5)/vec2(size);
            vec3 normal=vec3(plane.xy*vec2(gl_ProjectionMatrix[0].x,gl_ProjectionMatrix[1].y),
                dot(plane,uv*2.0-1.0)+2.0*z-1.0+gl_ProjectionMatrix[2].z);
            return abs((mat3(gl_ModelViewMatrixInverse)*normalize(normal)).z)<.06;
        }
        void main(){
            if(staticPass!=0){
                gl_Position=vec4(2.0*lightWorld(gl_Vertex.xyz)-1.0,1.0);
                return;
            }
            ivec2 size=textureSize(scene,0);
            int columns=size.x/stride;
            ivec2 pixel=ivec2(gl_VertexID%columns,gl_VertexID/columns)*stride;
            float z=texelFetch(scene,pixel,0).r;
            vec3 p=lightPosition((vec2(pixel)+.5)/vec2(size),z);
            gl_Position=(z>=.99999 || upright(pixel,size,z))?vec4(2,2,2,1):vec4(2.0*p-1.0,1);
            gl_PointSize=clamp(1.45+float(stride)*length(p.xy-.5)*3.5,1.5,4.0);
        })MAP";
        const char* fs="#version 130\nvoid main(){}";
        shader=api.program();
        for(auto text:{vs,fs}) {
            auto id=api.create(text==vs?0x8B31:0x8B30);
            api.source(id,1,&text,nullptr);
            api.compile(id);
            api.add(shader,id);
            api.erase(id);
        }
        api.link(shader);
        GLint ok{};
        api.query(shader,0x8B82,&ok);
        if(!ok)return false;
        api.gen(1,&fbo);
        glGenTextures(1,&texture);
        if(!texture || !fbo)return false;
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexImage2D(GL_TEXTURE_2D,0,0x81A6,extent,extent,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,0x884C,0x884E);
        api.bind(surface::framebuffer,fbo);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        api.attach(surface::framebuffer,surface::depth,GL_TEXTURE_2D,texture,0);
        return api.status(surface::framebuffer)==surface::ready;
    }
    /// При неподдерживаемой проекции оставляет исходное освещение.
    bool update(GLuint depth,int width,int height,GLuint casters) {
        GLfloat matrix[16]{};
        glGetFloatv(GL_PROJECTION_MATRIX,matrix);
        if(matrix[11]!=-1.f || matrix[14]>=0 || matrix[15]!=0)return false;
        if(!attempted) {
            if(!api.load())return false;
            surface::State guard(api);
            if(!init()){shader=0;return false;}
        }
        if(!shader)return false;
        surface::State guard(api);
        api.bind(surface::framebuffer,fbo);
        glViewport(0,0,extent,extent);
        glDepthRange(0,1);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glClearDepth(1);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(0x8642); // GL_PROGRAM_POINT_SIZE
        api.use(shader);
        direction(shader);
        api.active(surface::unit0);
        glBindTexture(GL_TEXTURE_2D,depth);
        api.integer(api.location(shader,"scene"),0);
        const int step=1+height/720;
        api.integer(api.location(shader,"stride"),step);
        auto pass=api.location(shader,"staticPass");
        api.integer(pass,0);
        // Процедурная сетка использует только gl_VertexID. Массивы игры
        // могут содержать гораздо меньше вершин, поэтому изолируем их в VAO.
        GLint previous{};
        glGetIntegerv(0x85B5,&previous);
        bindArray(emptyArray);
        glDrawArrays(GL_POINTS,0,(width/step)*(height/step));
        bindArray(previous);
        if(casters){
            api.integer(pass,1);
            glCallList(casters);
        }
        return true;
    }
};
}
