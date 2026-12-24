/**
 * Контроль направления динамического света на настоящем проходе WGL.
 * Скрытая сцена содержит серую плоскость и планку с тем же цветом.
 * Разность с плоским контрольным кадром изолирует вклад глубины.
 */
#include "../frame_clock.hpp"
#include "../enhance/gl.hpp"
#include <array>
#include <stdexcept>

namespace {
constexpr int extent=512;
using Sample=std::array<float,2>;

Sample render(rse::enhance::gl::Pass& pass,int side,bool raised,int mode) {
    glViewport(0,0,extent,extent);
    glDisable(GL_DITHER);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(.33f,.33f,.33f,1);
    glClearDepth(.50);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    if(side==2 || side==-2){
        for(int i:{-1,1}){
            glScissor(i<0?160:288,128,64,256);
            if(i*side<0)glClearColor(1,.65f,.12f,1);
            else glClearColor(.12f,.74f,1,1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
    }else if(side) {
        glScissor(side<0?160:288,128,64,256);
        glClearColor(1,.91f,.78f,1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    if(raised) {
        glScissor(252,160,8,192);
        glClearDepth(.445);
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    glDisable(GL_SCISSOR_TEST);
    rse::enhance::Settings settings{};
    settings.light=.36f;
    settings.geometry=1;
    settings.atmosphere=.8f;
    settings.reconstruction=mode;
    if(!pass.draw(extent,extent,settings) || !pass.environment || !pass.contactWidth)
        throw std::runtime_error("No depth or pyramid");
    glReadBuffer(GL_BACK);
    Sample result{};
    for(int i=0;i<2;++i) {
        std::array<unsigned char,8*64*4> pixels{};
        glReadPixels(i?262:242,224,8,64,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        for(size_t k=0;k<pixels.size();k+=4)
            result[i]+=(std::abs(side)==2?float(pixels[k])-pixels[k+2]:float(pixels[k+1]))/512.f;
    }
    if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("Failed GL readback");
    return result;
}

// Центральная плоскость остаётся серой. Переставляем только красный и
// синий слои поля по разные стороны от неё, не меняя яркость в центре.
void checkRoomDirection(){
    using namespace rse::enhance;
    using Upload=void(WINAPI*)(GLenum,GLint,GLint,GLsizei,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*);
    auto upload=gl::proc<Upload>("glTexImage3D");
    if(!upload)throw std::runtime_error("No 3D textures");
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-1,1,-1,1,1,128);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gl::Pass pass;
    Settings settings{};
    settings.light=.36f;
    settings.geometry=1;
    settings.atmosphere=.8f;
    GLuint id{};
    glGenTextures(1,&id);
    constexpr GLenum volume=0x806F;
    gl::RoomTexture room{id,-50,-50,-66,.01f,.01f,.01f};
    for(int sign:{1,-1,0}){
        glBindTexture(volume,id);
        glTexParameteri(volume,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(volume,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        std::array<unsigned char,12> rgb{};
        for(int i=0;i<3;i++){
            int tint=(i-1)*sign*95;
            rgb[4*i]=static_cast<unsigned char>(128+tint);
            rgb[4*i+1]=128;
            rgb[4*i+2]=static_cast<unsigned char>(128-tint);
            rgb[4*i+3]=255;
        }
        upload(volume,0,GL_RGBA8,1,1,3,0,GL_RGBA,GL_UNSIGNED_BYTE,rgb.data());
        glBindTexture(volume,0);
        glClearColor(.42f,.42f,.42f,1);
        glClearDepth(128.0/127*(1.0-1.0/16));
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        if(!pass.draw(extent,extent,settings,true,0,true,room))throw std::runtime_error("Room draw");
        unsigned char c[4]{};
        glReadPixels(256,256,1,1,GL_RGBA,GL_UNSIGNED_BYTE,c);
        printf("Room direction %d RGB %u %u %u\n",sign,c[0],c[1],c[2]);
        int delta=c[0]-c[2];
        if(glGetError()!=GL_NO_ERROR || (sign?sign*delta<8:std::abs(delta)>2))
            throw std::runtime_error("Wrong directional response");
    }
    glDeleteTextures(1,&id);
}

void checkSequence(int mode) {
    printf("Reconstruction %d\n",mode);
    rse::enhance::gl::Pass pass;
    float first=0;
    for(int side:{-1,0,1,-1}) {
        auto flat=render(pass,side,false,mode);
        auto raised=render(pass,side,true,mode);
        float left=flat[0]-raised[0],right=flat[1]-raised[1];
        printf("source %d | shadow left %.3f right %.3f\n",side,left,right);
        if(!side && std::abs(left-right)>.5f)throw std::runtime_error("Ambient light bias");
        if(side && side*(left-right)<.5f)throw std::runtime_error("Shadow does not follow light");
        if(side==-1) {
            if(first && std::abs(first-right)>.1f)throw std::runtime_error("Unstable response");
            first=right;
        }
    }
}
}

/// Проверяет смену стороны источника и возврат без следа предыдущего кадра.
int main() try {
    auto window=CreateWindowW(L"STATIC",L"Light test",WS_POPUP,0,0,extent,extent,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    if(!window)return 2;
    auto dc=GetDC(window);
    PIXELFORMATDESCRIPTOR desc{};
    desc.nSize=sizeof(desc);
    desc.nVersion=1;
    desc.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
    desc.iPixelType=PFD_TYPE_RGBA;
    desc.cColorBits=32;
    desc.cDepthBits=24;
    if(!SetPixelFormat(dc,ChoosePixelFormat(dc,&desc),&desc))return 2;
    auto context=wglCreateContext(dc);
    if(!wglMakeCurrent(dc,context))return 2;
    for(int mode:{0,1,2})checkSequence(mode);
    if(rse::enhance::depthLightingEnabled()){
        rse::enhance::gl::Pass pass;
        for(int side:{2,-2}){
            auto flat=render(pass,side,false,0);
            auto raised=render(pass,side,true,0);
            float left=raised[0]-flat[0],right=raised[1]-flat[1];
            printf("Opposing lamps %d: R-B change %.2f / %.2f\n",side,left,right);
            if(left*side<1.f || right*side> -1.f)throw std::runtime_error("Lamp colour lost");
        }
    }else checkRoomDirection();
    wglMakeCurrent(nullptr,nullptr);
    wglDeleteContext(context);
    ReleaseDC(window,dc);
    DestroyWindow(window);
    return 0;
} catch(const std::exception& error) {
    fprintf(stderr,"%s\n",error.what());
    return 1;
}
