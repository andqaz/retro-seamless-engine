/**
 * Аппаратная проверка Enhance для WGL и D3D9Ex. Сравнивает выходные
 * пиксели с исходными и контролирует восстановление состояния API.
 */
#include "../frame_clock.hpp"
#include <initializer_list>
#include <memory>
#include "../enhance/gl.hpp"
#include <d3d9.h>
#include "../enhance/d3d9.hpp"
#include "pass_timing.hpp"

bool verify8(HWND window,unsigned width,unsigned height);

namespace {
bool verify9(HWND window,unsigned width,unsigned height) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IDirect3D9Ex> api;
    ComPtr<IDirect3DDevice9Ex> device;
    if(FAILED(Direct3DCreate9Ex(D3D_SDK_VERSION,&api))) return false;
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed=TRUE;
    pp.BackBufferWidth=width;
    pp.BackBufferHeight=height;
    pp.BackBufferFormat=D3DFMT_X8R8G8B8;
    pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow=window;
    if(FAILED(api->CreateDeviceEx(0,D3DDEVTYPE_HAL,window,D3DCREATE_HARDWARE_VERTEXPROCESSING,&pp,nullptr,&device))) return false;
    auto d=device.Get();
    d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff804020,1,0);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
    rse::enhance::Pass9 pass;
    if(pass.process(d,{})!=S_FALSE) return false;
    auto hr=pass.process(d,{.5f,1,.4f});
    DWORD blend{};
    d->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend);
    ComPtr<IDirect3DSurface9> back,image;
    if(SUCCEEDED(hr)) hr=d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back);
    if(SUCCEEDED(hr)) hr=d->CreateOffscreenPlainSurface(width,height,pp.BackBufferFormat,D3DPOOL_SYSTEMMEM,&image,nullptr);
    if(SUCCEEDED(hr)) hr=d->GetRenderTargetData(back.Get(),image.Get());
    D3DLOCKED_RECT lock{};
    if(SUCCEEDED(hr)) hr=image->LockRect(&lock,nullptr,D3DLOCK_READONLY);
    unsigned rgb{};
    if(SUCCEEDED(hr)) {
        rgb=*static_cast<unsigned*>(lock.pBits)&0xffffff;
        image->UnlockRect();
    }
    std::printf("D3D9Ex hr=%08lx rgb=%06x blend=%lu\n",hr,rgb,blend);
    if(FAILED(hr) || (rgb>>16)<=128 || (rgb&255)>=32 || !blend) return false;
    d->Clear(0,nullptr,D3DCLEAR_TARGET,0xff404040,1,0);
    if(FAILED(pass.process(d,{0,0,0,.8f,.65f,true})) ||
       FAILED(d->GetRenderTargetData(back.Get(),image.Get())) ||
       FAILED(image->LockRect(&lock,nullptr,D3DLOCK_READONLY))) return false;
    const auto* row=static_cast<const unsigned*>(lock.pBits);
    auto left=row[width/4]&255, right=row[width*3/4]&255;
    image->UnlockRect();
    std::printf("D3D9Ex split: %u / %u\n",left,right);
    if(left!=64 || right<=64 || right>=110) return false;
    if(width==128) {
        if(!rse::enhance::attachDepth9(d,width,height)) {
            std::puts("INTZ unavailable, color fallback only");
            return true;
        }
        ComPtr<IDirect3DSurface9> original,restored;
        D3DRECT stripe{64,0,65,128};
        if(FAILED(d->GetDepthStencilSurface(&original)) ||
           FAILED(d->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0xff787878,.80f,0)) ||
           FAILED(d->Clear(1,&stripe,D3DCLEAR_ZBUFFER,0,.79f,0)) ||
           FAILED(pass.process(d,{0,0,0,0,0,false,.1f,0,0,.85f})) ||
           FAILED(d->GetDepthStencilSurface(&restored)) || original.Get()!=restored.Get() ||
           FAILED(d->GetRenderTargetData(back.Get(),image.Get())) ||
           FAILED(image->LockRect(&lock,nullptr,D3DLOCK_READONLY)))return false;
        auto pixels=reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(lock.pBits)+64*lock.Pitch);
        const auto ridge=pixels[64]&255,plane=pixels[16]&255;
        image->UnlockRect();
        std::printf("D3D9Ex runtime=%u ridge=%lu plane=%lu\n",pass.features(),ridge,plane);
        return (pass.features()&2) && ridge>plane && plane==120;
    }
    const rse::enhance::Settings balanced{.08f,.10f,.15f,.10f,.16f,false,.04f,0,0,.12f};
    bool ok=rse::test::passTiming("D3D9Ex",width,height,
        [&]{ return pass.process(d,balanced)==S_OK; },
        [&]{ return SUCCEEDED(d->GetRenderTargetData(back.Get(),image.Get())); });
    return ok && SUCCEEDED(d->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend)) && blend;
}

bool verifyGL(HWND window) {
    auto dc=GetDC(window);
    PIXELFORMATDESCRIPTOR format{};
    format.nSize=sizeof(format);
    format.nVersion=1;
    format.dwFlags=PFD_SUPPORT_OPENGL|PFD_DRAW_TO_WINDOW|PFD_DOUBLEBUFFER;
    format.iPixelType=PFD_TYPE_RGBA;
    format.cColorBits=32;
    format.cDepthBits=24;
    if(!SetPixelFormat(dc,ChoosePixelFormat(dc,&format),&format)) return false;
    auto context=wglCreateContext(dc);
    if(!context || !wglMakeCurrent(dc,context)) return false;
    std::printf("GL %s\n",glGetString(GL_RENDERER));
    rse::enhance::gl::Pass pass;
    glEnable(GL_BLEND);
    glBindTexture(GL_TEXTURE_2D,42);
    auto fill=[](int x,int y,int size,int grey) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(x,y,size,size);
        float value=float(grey)/255;
        glClearColor(value,value,value,1);
        glClear(GL_COLOR_BUFFER_BIT);
    };
    auto read=[](int x,int y) {
        unsigned char pixel[4]{};
        glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
        return int(pixel[0]);
    };
    fill(0,0,128,120);
    fill(64,64,1,130);
    fill(65,64,1,140);
    fill(20,20,20,255);
    if(!pass.draw(128,128,{1,1,1})) return false;
    GLint binding{};
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
    int flat=read(5,5),detail=read(64,64),edge=read(20,20),line=read(20,24);
    auto error=glGetError();
    std::printf("GL flat=%d detail=%d corner=%d line=%d binding=%d error=%x\n",flat,detail,edge,line,binding,error);
    bool ok=flat==120 && detail>130 && detail<=140 && edge<255 && line==255 &&
        binding==42 && glIsEnabled(GL_BLEND) && glIsEnabled(GL_SCISSOR_TEST) && !error;
    fill(0,0,128,64);
    ok=pass.draw(128,128,{0,0,0,.8f,.65f,true}) && ok;
    std::printf("GL environment=%d\n",int(pass.environment));
    ok=ok && (!pass.generate || pass.environment);
    std::printf("GL split: %d / %d\n",read(32,0),read(96,0));
    ok=ok && read(32,0)==64 && read(96,0)>64 && read(96,0)<110;
    fill(0,0,128,110);
    fill(64,64,1,125);
    ok=pass.draw(128,128,{0,0,0,1,0,false}) && ok;
    std::printf("GL learned residual: %d -> %d\n",125,read(64,64));
    ok=ok && read(64,64)>125 && read(64,64)<=140 && read(10,10)==110;
    // Резкая двухцветная граница при восстановлении не должна терять контраст.
    fill(0,0,128,70);
    fill(64,64,64,170);
    ok=pass.draw(128,128,{.6f,.3f,.8f,.8f,.65f,false}) && ok;
    std::printf("GL protected corner: %d / %d\n",read(63,64),read(64,64));
    ok=ok && read(63,64)==70 && read(64,64)==170;
    // Перемещение прямоугольника выявляет ореолы вокруг текста и шлейф в фоне.
    int maxShift=0;
    for(int offset=24;offset<56;++offset) {
        fill(0,0,128,70);
        fill(offset,36,40,170);
        ok=pass.draw(128,128,{.35f,.2f,.3f,.45f,.10f,false,.20f,.35f,.8f}) && ok;
        for(int i=-12;i<=12;++i) {
            int diff=abs(read(offset+i,54)-(i<0?70:170));
            if(diff>maxShift) maxShift=diff;
        }
    }
    std::printf("Moving edge: max drift %d / 255\n",maxShift);
    ok=ok && maxShift<=2;
    rse::enhance::Settings grid{};
    grid.reconstruction=3;
    fill(0,0,128,40);
    fill(0,2,2,200);
    fill(2,0,2,200);
    fill(20,20,1,240);
    ok=pass.draw(128,128,grid) && ok;
    int corner=read(2,2);
    std::printf("Pixel grid GL: corner %d stroke %d\n",corner,read(20,20));
    ok=ok && corner>=112 && corner<=115 && read(3,3)==40 && read(20,20)==240;
    // Один цвет и разные глубины позволяют отличить работу с Z от резкости.
    rse::enhance::Settings geometry{0,0,0,0,0,false,0,0,0,.85f};
    fill(0,0,128,120);
    glDepthMask(GL_TRUE);
    glClearDepth(.80);
    glClear(GL_DEPTH_BUFFER_BIT);
    glScissor(64,0,1,128);
    glClearDepth(.79);
    glClear(GL_DEPTH_BUFFER_BIT);
    ok=pass.draw(128,128,geometry) && ok;
    int ridge=read(64,64),plane=read(16,16);
    std::printf("Geometry ridge %d plane %d depth width %d\n",ridge,plane,pass.depthWidth);
    ok=ok && ridge>120 && plane==120 && pass.depthWidth==128 && glGetError()==GL_NO_ERROR;
    // На расстоянии восьми пикселей проверяется только дальняя выборка.
    // Небольшой перепад даёт контактную тень, далёкий объект её не даёт.
    const int contact=read(56,64);
    fill(0,0,128,120);
    glScissor(64,0,1,128);
    glClearDepth(.30);
    glClear(GL_DEPTH_BUFFER_BIT);
    ok=pass.draw(128,128,geometry) && ok;
    const int distant=read(56,64);
    std::printf("Contact %d, distant silhouette %d\n",contact,distant);
    ok=ok && contact<plane && distant==plane;
    // Два исходных кадра, затем смена размера и резкая смена содержимого.
    auto temporal=geometry;
    temporal.reconstruction=2;
    fill(0,0,128,70);
    ok=pass.draw(128,128,temporal) && !pass.temporalReady && ok;
    fill(0,0,128,70);
    ok=pass.draw(128,128,temporal) && pass.temporalReady && pass.contactWidth==64 && pass.contactHeight==64 && ok;
    fill(0,0,128,190);
    ok=pass.draw(128,128,temporal) && read(20,20)==190 && ok;
    ok=pass.draw(96,96,temporal) && !pass.temporalReady && ok;
    std::printf("Temporal history and resize: %s\n",ok?"passed":"failed");
    // Измеряется пакет без SwapBuffers. Завершаем очередь только на границах
    // измерения, чтобы не добавлять синхронизацию CPU и GPU к каждому кадру.
    constexpr int width=2560,height=1440,frames=120;
    SetWindowPos(window,nullptr,0,0,width,height,SWP_NOACTIVATE|SWP_NOZORDER);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0,0,width,height);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_BLEND);
    glRasterPos2f(-1,-1);
    // Не даём аппаратному сжатию однородного фона занизить затраты на память.
    auto pixels=std::make_unique<unsigned[]>(width*height);
    unsigned seed=15;
    for(int i=0;i<width*height;++i) {
        seed=seed*1664525u+1013904223u;
        pixels[i]=seed|0xff000000u;
    }
    glDrawPixels(width,height,GL_RGBA,GL_UNSIGNED_BYTE,pixels.get());
    fill(990,890,20,255);
    glDisable(GL_SCISSOR_TEST);
    for(auto profile:{rse::enhance::Settings{.35f,.2f,.3f},rse::enhance::Settings{.35f,.2f,.3f,.8f,.65f},
                      rse::enhance::Settings{.35f,.2f,.3f,.7f,.08f,false,.65f,.45f},
                      rse::enhance::Settings{.35f,.2f,.3f,.45f,.10f,false,.20f,.35f,.8f},geometry}) {
        for(int i=0;i<8;++i) ok=pass.draw(width,height,profile) && ok;
        glFinish();
        LARGE_INTEGER freq{},start{},end{};
        QueryPerformanceFrequency(&freq);
        QueryPerformanceCounter(&start);
        for(int i=0;i<frames;++i) ok=pass.draw(width,height,profile) && ok;
        glFinish();
        QueryPerformanceCounter(&end);
        ok=ok && glGetError()==GL_NO_ERROR && read(1000,900)==255;
        std::printf("WGL %s %dx%d mean %.3f ms per pass (%d frames, no swap)\n",profile.geometry?"Geometry":profile.atmosphere?"Atmosphere":profile.surface?"Relief":profile.recovery?"Vivid":"Classic",width,height,
                    1000.*double(end.QuadPart-start.QuadPart)/double(freq.QuadPart)/frames,frames);
    }
    wglMakeCurrent(nullptr,nullptr);
    wglDeleteContext(context);
    ReleaseDC(window,dc);
    return ok;
}
}
int main() {
    bool passed=true;
    for(unsigned width:{128u,1920u,2560u}) {
        auto wnd=CreateWindowW(L"STATIC",L"RSE test",WS_POPUP,0,0,128,128,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
        const unsigned height=width==128?128:width*9/16;
        if(!wnd) return 1;
        if(width==128 && !verifyGL(wnd)) passed=false;
        if(!verify8(wnd,width,height)) passed=false;
        if(!verify9(wnd,width,height)) passed=false;
        DestroyWindow(wnd);
    }
    return passed?0:1;
}
