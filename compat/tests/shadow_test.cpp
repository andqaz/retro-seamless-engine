/**
 * Тест реального WGL-буфера. Проверяет, что наложение двух частей даёт
 * одинаковую плотность, полутень ограничена краями и GL-состояние сохранено.
 */
#define NOMINMAX
#include "../enhance/projection_mask.hpp"
#include "../enhance/material_gl.hpp"
#include "../frame_clock.hpp"
#include "../enhance/gl.hpp"
#include "surface_response_test.hpp"
#include "../goldsrc/studio_materials.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <vector>
#include <cstdio>
#include <stdexcept>

namespace {
void rectangle(void* position) {
    const float x=*static_cast<float*>(position);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0,0,0,.4f);
    glRectf(x,-.6f,x+.9f,.6f);
}
void checkMask() {
    glViewport(0,0,256,256);
    glClearColor(1,1,1,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    float x=-.75f,y=-.15f;
    if(!rse::shadow::submit(rectangle,&x)||!rse::shadow::submit(rectangle,&y))
        throw std::runtime_error("Mask unavailable");
    rse::shadow::composite();
    std::array<unsigned char,256> row{};
    glReadPixels(0,128,256,1,GL_RED,GL_UNSIGNED_BYTE,row.data());
    printf("outer %d edge %d single %d overlap %d\n",row[0],row[32],row[64],row[128]);
    if(row[0]!=255 || row[64]!=row[128] || row[64]>210 || row[32]<=row[64] || row[32]>=255 ||
       glIsEnabled(GL_BLEND) || !glIsEnabled(GL_DEPTH_TEST) || glGetError())
        throw std::runtime_error("Unexpected projection");
    glClear(GL_COLOR_BUFFER_BIT);
    if(!rse::shadow::submit(rectangle,&y))throw std::runtime_error("Split mask unavailable");
    rse::shadow::composite(true);
    glReadPixels(0,128,256,1,GL_RED,GL_UNSIGNED_BYTE,row.data());
    if(row[127]!=255 || row[128]>=210 || glIsEnabled(GL_SCISSOR_TEST) || glGetError())
        throw std::runtime_error("Split projection leaked across divider");
    printf("Split projection: left %d right %d\n",row[127],row[128]);
    rse::shadow::release();
}

// Свет сверху справа. На стене за квадратом должна появиться смещённая тень,
// тогда как сам квадрат и свободный участок справа остаются светлыми.
void checkLightMap() {
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-1,1,-1,1,1,100);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    rse::enhance::gl::Pass pass;
    rse::enhance::Settings settings{};
    settings.geometry=.5f;
    settings.light=.5f;
    auto frame=[&](bool blocker) {
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glColor3f(.5f,.5f,.5f);
        auto square=[](float half,float z) {
            glBegin(GL_QUADS);
            glVertex3f(-half,-half,z);glVertex3f(half,-half,z);
            glVertex3f(half,half,z);glVertex3f(-half,half,z);
            glEnd();
        };
        square(21,-20);
        if(blocker)square(1.5f,-10);
        if(!pass.draw(256,256,settings,true) || !pass.mapped)throw std::runtime_error("No light map");
        unsigned char value[4]{};
        glReadPixels(102,151,1,1,GL_RGBA,GL_UNSIGNED_BYTE,value);
        return int(value[0]);
    };
    int lit=frame(false),shadow=frame(true),clear=frame(false);
    printf("Light map wall %d blocked %d restored %d\n",lit,shadow,clear);
    if(glGetError())throw std::runtime_error("Light map GL error");
    settings.split=true;
    settings.atmosphere=.8f;
    const int original=frame(true);
    unsigned char right[4]{};
    glReadPixels(180,151,1,1,GL_RGBA,GL_UNSIGNED_BYTE,right);
    printf("Split lighting: left %d right %d\n",original,right[0]);
    if(std::abs(original-128)>1 || std::abs(int(right[0])-128)<5)
        throw std::runtime_error("Split lighting mismatch");
    if(lit-shadow<10 || clear!=lit)throw std::runtime_error("Shadow not tracking occluder");
}

// Предмет исключён из кадра камеры. В карту света он попадает только
// из геометрии мира. Вращаем камеру вокруг ожидаемого центра тени.
void checkWorldAnchor() {
    using namespace rse::enhance;
    auto list=glGenLists(1);
    if(!list)throw std::runtime_error("No static geometry list");
    glNewList(list,GL_COMPILE);
    glBegin(GL_QUADS);
    glVertex3f(-1.5f,-1.5f,-10);glVertex3f(1.5f,-1.5f,-10);
    glVertex3f(1.5f,1.5f,-10);glVertex3f(-1.5f,1.5f,-10);
    glEnd();
    glEndList();
    gl::Pass pass;
    Settings settings{};
    settings.geometry=.5f;
    settings.light=.5f;
    int minimum=255,maximum=0;
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    for(float angle:{-40.f,-20.f,0.f,20.f,40.f}){
        glLoadIdentity();
        glTranslatef(0,0,-20);
        glRotatef(angle,0,1,0);
        glTranslatef(4.1f,-3.6f,20);
        for(int enabled:{0,1}) {
            glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            glBegin(GL_QUADS);
            glVertex3f(-60,-60,-20);glVertex3f(60,-60,-20);
            glVertex3f(60,60,-20);glVertex3f(-60,60,-20);
            glEnd();
            if(!pass.draw(256,256,settings,true,enabled?list:0) || !pass.mapped)
                throw std::runtime_error("Static pass unavailable");
            unsigned char pixel[4]{};
            glReadPixels(128,128,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            // По обе стороны центра лучи должны выходить из тени.
            for(int x:{103,153}){
                unsigned char outside[4]{};
                glReadPixels(x,128,1,1,GL_RGBA,GL_UNSIGNED_BYTE,outside);
                if(outside[0]<140)throw std::runtime_error("Shadow leaked beyond caster");
            }
            if(!enabled && pixel[0]<142)throw std::runtime_error("Wall acne");
            if(enabled){
                minimum=std::min(minimum,int(pixel[0]));
                maximum=std::max(maximum,int(pixel[0]));
            }
        }
    }
    glPopMatrix();
    glDeleteLists(list,1);
    printf("World anchor five views: %d..%d\n",minimum,maximum);
    if(maximum>125 || maximum-minimum>3 || glGetError())
        throw std::runtime_error("Static shadow changed under camera motion");
}

// Одинаковая перспективная сцена и профиль. Меняется лишь карта света.
// Две плоскости с разрывом глубины, но без углубления в стене.
// Цвет фона за силуэтом должен остаться равномерным.
void checkSilhouette(){
    using namespace rse::enhance;
    gl::Pass pass;
    Settings profile{.12f,.25f,.30f,.24f,.36f,false,.14f,.40f,.80f,.58f,1};
    glViewport(0,0,256,256);
    glDepthMask(GL_TRUE);
    glDisable(GL_SCISSOR_TEST);
    glClearDepth(.95);
    glClearColor(.48f,.48f,.48f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0,0,128,256);
    glClearDepth(.94);
    glClearColor(.16f,.16f,.16f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    if(!pass.draw(256,256,profile,true,0,true))throw std::runtime_error("Silhouette pass failed");
    std::array<unsigned char,32*4> line{};
    glReadPixels(128,128,32,1,GL_RGBA,GL_UNSIGNED_BYTE,line.data());
    printf("Wall profile:");
    for(int i=0;i<16;++i)printf(" %d",line[i*4]);
    printf(" reference %d\n",line[124]);
    for(int i=0;i<16;++i){
        int deviation=std::abs(int(line[4*i])-line[124]);
        if(deviation>(i==0?10:5))throw std::runtime_error("Silhouette halo");
    }
}

// Двухцветный стык на затенённом полу не должен вернуть цвет исходного
// буфера на первом светлом пикселе. Держим глубину постоянной, как у подошвы.
void checkShadowEdge(GLuint volume){
    using namespace rse::enhance;
    gl::Pass pass;
    Settings profile{.12f,.25f,.30f,.24f,.36f,false,.14f,.40f,.80f,.58f,1};
    gl::Support support{};
    support.height=62;
    gl::RoomTexture room{volume,-200,-200,-200,.0025f,.0025f,.0025f,&support,1};
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glViewport(0,0,256,256);
    glClearDepth(.5);
    glClearColor(.4f,.4f,.4f,1);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0,0,128,256);
    glClearColor(.03f,.03f,.03f,1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    if(!pass.draw(256,256,profile,true,0,true,room))throw std::runtime_error("Contact edge draw");
    std::array<unsigned char,32*4> line{};
    glReadPixels(128,128,32,1,GL_RGBA,GL_UNSIGNED_BYTE,line.data());
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    printf("Contact edge %d, floor %d\n",line[0],line[124]);
    if(line[0]>line[124]+5 || line[124]>95)throw std::runtime_error("Contact edge leak");
}

void benchmarkMap(HWND window) {
    constexpr int w=1920,h=1080,count=90;
    if(!SetWindowPos(window,nullptr,0,0,w,h,SWP_NOACTIVATE|SWP_NOZORDER))
        throw std::runtime_error("Benchmark resize failed");
    glViewport(0,0,w,h);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClearDepth(.95);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    rse::enhance::gl::Pass pass;
    rse::enhance::Settings profile{.12f,.25f,.30f,.24f,.36f,false,.14f,.40f,.80f,.58f,1};
    using Clock=std::chrono::steady_clock;
    for(bool map:{false,true}) {
        for(int i=0;i<12;i++)pass.draw(w,h,profile,map);
        glFinish();
        auto start=Clock::now();
        for(int i=0;i<count;i++)pass.draw(w,h,profile,map);
        glFinish();
        auto elapsed=std::chrono::duration<double,std::milli>(Clock::now()-start);
        if(pass.mapped!=map || glGetError())throw std::runtime_error("Invalid benchmark");
        printf("1920x1080 Maximum map %d %.3f ms/pass\n",int(map),elapsed.count()/count);
    }
    // Для пути BSP используем то же разрешение и профиль, но отдельную
    // объёмную текстуру и четыре опоры, как при отрисовке комнаты.
    using Upload=void(WINAPI*)(GLenum,GLint,GLint,GLsizei,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
    auto upload=rse::enhance::gl::proc<Upload>("glTexImage3D");
    if(!upload)throw std::runtime_error("No volume support");
    GLuint id{};
    glGenTextures(1,&id);
    glBindTexture(0x806F,id);
    glTexParameteri(0x806F,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    unsigned sample=0xff808080u;
    upload(0x806F,0,GL_RGBA8,1,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,&sample);
    glBindTexture(0x806F,0);
    rse::enhance::gl::Support actors[4]{};
    for(int i=0;i<4;++i){
        auto& a=actors[i];
        a.u=a.x=float(i*70-105);
        a.height=68;
        a.z=-40;
    }
    rse::enhance::gl::RoomTexture room{id,-200,-200,-200,.0025f,.0025f,.0025f,actors,4};
    auto run=[&]{
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        if(!pass.draw(w,h,profile,true,0,true,room))throw std::runtime_error("Room benchmark");
    };
    for(int i=0;i<12;++i)run();
    glFinish();
    for(int j=0;j<5;++j){
        auto start=Clock::now();
        for(int i=0;i<count;++i)run();
        glFinish();
        auto elapsed=std::chrono::duration<double,std::milli>(Clock::now()-start);
        printf("BSP 1080p %.4f ms/pass\n",elapsed.count()/count);
    }
    checkShadowEdge(id);
    glDeleteTextures(1,&id);
    if(glGetError())throw std::runtime_error("Invalid room benchmark");
}

// Два поля с одинаковой яркостью и цветным зерном разделены тонкой
// тёмной линией. Удаление шума не должно размывать этот контур.
void checkMaterialDetail(){
    std::array<unsigned char,128*128*4> pixels{};
    glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    int peak=0;
    for(int y=8;y<120;++y){
        for(int x=8;x<48;++x){
            auto i=4*(128*y+x);
            peak=std::max(peak,std::abs(pixels[i]-pixels[i+2]));
        }
        int line=pixels[4*(128*y+64)];
        if(line>54 || pixels[4*(128*y+60)]<91)
            throw std::runtime_error("Thin line lost");
    }
    printf("Material chroma peak %d (source 24)\n",peak);
    if(peak>=24)throw std::runtime_error("Chroma noise amplified");
}

// Периодический эталон с наклонными полосами и разной шириной борозд.
// Из исходных размеров 128×128 на GPU передаём только усреднённые 64×64.
double pattern(int x,int y){
    constexpr double angle=6.283185307179586/128;
    return 128+38*std::sin(angle*(8*x+5*y))+20*std::cos(angle*(4*x-14*y))+
           10*std::sin(angle*(19*x+9*y));
}
void checkRestoration(){
    std::array<unsigned char,128*128*4> pixels{};
    glGetTexImage(GL_TEXTURE_2D,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    double error=0;
    for(int y=0;y<128;++y)for(int x=0;x<128;++x){
        size_t offset=4*(y*128+x);
        double diff=pixels[offset]-pattern(x,y);
        error+=diff*diff;
        if(pixels[offset+3]!=255 || pixels[offset]!=pixels[offset+1] ||
           pixels[offset]!=pixels[offset+2])throw std::runtime_error("Changed neutral color");
    }
    double rmse=std::sqrt(error/(128*128));
    printf("World detail RMSE %.3f\n",rmse);
    if(rmse>(rse::material::neuralCount()?2.5:4.5))
        throw std::runtime_error("Detail regression");
}

// Время перестроения текстуры при загрузке. Генерация входных данных
// и загрузка в видеопамять не входят в измеряемый интервал.
void measurePreparation(GLuint id){
    constexpr int size=256;
    std::vector<unsigned> pixels(size*size);
    for(int y=0;y<size;++y)for(int x=0;x<size;++x)
        pixels[y*size+x]=0xff000000u+0x010101u*unsigned(pattern(x,y)+.5);
    std::array<double,15> elapsed{};
    using Clock=std::chrono::steady_clock;
    for(auto& time:elapsed){
        glBindTexture(GL_TEXTURE_2D,id);
        for(int n=size,level=0;n;n/=2,++level)
            glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA8,n,n,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        rse::material::restart();
        glFinish();
        auto start=Clock::now();
        rse::material::process();
        glFinish();
        time=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        GLint w{};
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);
        if(w!=2*size)throw std::runtime_error("Skipped preparation");
    }
    std::sort(elapsed.begin(),elapsed.end());
    printf("Material 256x256 median %.4f ms\n",elapsed[7]);
    // Даём сканеру завершить обход объектов и измеряем обращения к готовому кешу.
    for(int i=0;i<32;++i)rse::material::process();
    const unsigned count=rse::material::neuralCount();
    constexpr int iterations=10000;
    auto begin=Clock::now();
    for(int i=0;i<iterations;++i)rse::material::process();
    const auto ns=std::chrono::duration<double,std::nano>(Clock::now()-begin).count();
    if(count!=rse::material::neuralCount())throw std::runtime_error("Texture rebuilt on cache hit");
    printf("Material warm cache %.1f ns/call\n",ns/iterations);
}

// Проверяем размер перед чтением, чтобы не выгрузить 4× в буфер теста 2×.
void checkScale4(){
    GLuint id{};
    glGenTextures(1,&id);
    glBindTexture(GL_TEXTURE_2D,id);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    std::array<unsigned,64*64> input{};
    input.fill(0xff606060);
    for(int n=64,l=0;n;n/=2,++l)
        glTexImage2D(GL_TEXTURE_2D,l,GL_RGBA8,n,n,0,GL_RGBA,GL_UNSIGNED_BYTE,input.data());
    for(int i=0;i<2;++i){
        rse::material::restart();
        rse::material::process();
        glBindTexture(GL_TEXTURE_2D,id);
        GLint width{};
        glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
        if(width!=256 || glGetError())throw std::runtime_error("Scale4 cache size");
    }
    glDeleteTextures(1,&id);
    rse::material::release();
    puts("Scale4 dimensions and reuse passed");
}

void checkMaterial() {
    GLuint ids[3]{};
    glGenTextures(3,ids);
    for(int i=0;i<3;i++) {
        glBindTexture(GL_TEXTURE_2D,ids[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i==1?GL_LINEAR:GL_LINEAR_MIPMAP_LINEAR);
        std::array<unsigned,64*64> data{};
        data.fill(0xff606060);
        for(int y=0;y<64;++y){
            for(int x=0;x<26;++x)data[64*y+x]=((x+y)%2)?0xff54606c:0xff6c6054;
            data[64*y+32]=0xff181818;
        }
        if(i==2)for(int y=0;y<64;++y)for(int x=0;x<64;++x){
            int u=x*2,v=y*2;
            auto mean=(pattern(u,v)+pattern(u+1,v)+pattern(u,v+1)+pattern(u+1,v+1))*.25;
            data[y*64+x]=0xff000000u+0x010101u*unsigned(mean+.5);
        }
        for(int n=64,level=0;n;n/=2,level++)
            glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA8,n,n,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
    }
    for(int repeat=0;repeat<2;repeat++) {
        rse::material::restart();
        rse::material::process();
        GLint capacity{};
        glGetIntegerv(0x8B49,&capacity);
        if(capacity>=2960 && rse::material::neuralCount()!=(repeat?0u:2u))
            throw std::runtime_error("World network unavailable or repeated");
        for(int i=0;i<3;i++) {
            glBindTexture(GL_TEXTURE_2D,ids[i]);
            GLint w{};
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);
            if(w!=(i==1?64:128))throw std::runtime_error("Invalid texture size");
            if(!i)checkMaterialDetail();
            if(i==2)checkRestoration();
        }
    }
    // Модель впервые появилась после общего прохода. Повторное
    // объявление в следующем цикле не должно менять готовый атлас.
    GLint capacity{};
    glGetIntegerv(0x8B49,&capacity);
    if(capacity>=2960){
        std::array<unsigned,81> header{};
        header[0]=0x54534449;header[1]=10;header[18]=sizeof(header);
        header[35]=24;header[45]=1;header[46]=244;
        header[78]=header[79]=64;header[80]=ids[2];
        for(int iteration=0;iteration<2;++iteration){
            rse::material::restart();
            rse::studio::registerMaterials(reinterpret_cast<unsigned char*>(header.data()));
            rse::material::process();
            glBindTexture(GL_TEXTURE_2D,ids[2]);
            GLint width{},base{};
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&width);
            glGetTexParameteriv(GL_TEXTURE_2D,0x813C,&base);
            if(width!=128 || base!=0 || rse::material::characterCount()!=(iteration?0u:1u))
                throw std::runtime_error("Late character atlas resized twice");
        }
        puts("Character texture: late registration and reuse passed");
    }
    measurePreparation(ids[0]);
    if(glGetError())throw std::runtime_error("Material GL error");
    glDeleteTextures(3,ids);
    printf("Material parameters %u\n",rse::material::networkSize());
    rse::material::release();
    puts("Material 2x, no double upscale, no UI change");
}
}
/// Создаёт отдельный контекст, при сбое теста возвращает ненулевой код.
int main() try {
    auto window=CreateWindowW(L"STATIC",L"Mask",WS_POPUP,0,0,256,256,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!window)return 2;
    auto dc=GetDC(window);
    PIXELFORMATDESCRIPTOR p{};
    p.nSize=sizeof(p);p.nVersion=1;p.cColorBits=32;p.cDepthBits=24;
    p.dwFlags=PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER|PFD_DRAW_TO_WINDOW;
    if(!SetPixelFormat(dc,ChoosePixelFormat(dc,&p),&p))return 2;
    auto ctx=wglCreateContext(dc);
    if(!wglMakeCurrent(dc,ctx))return 2;
    checkMask();
    SetEnvironmentVariableA("RSE_UPSCALE","2");
    checkMaterial();
    SetEnvironmentVariableA("RSE_UPSCALE","4");
    checkScale4();
    checkLightMap();
    checkWorldAnchor();
    checkResponse();
    checkSilhouette();
    benchmarkMap(window);
    wglMakeCurrent(nullptr,nullptr);
    wglDeleteContext(ctx);
    ReleaseDC(window,dc);
    DestroyWindow(window);
    return 0;
} catch(const std::exception& e) {
    fprintf(stderr,"%s\n",e.what());
    return 1;
}
