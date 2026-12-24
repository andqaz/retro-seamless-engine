/**
 * Проверка реальных состояний локальных D3D8 и MiniGL на скрытом окне.
 * Запускать отдельным процессом для каждого варианта настроек после сборки DLL.
 */
#define NOMINMAX
#include <windows.h>
#include <gl/GL.h>
#define WINBOOL BOOL
#define __MSABI_LONG(value) value##L
#pragma warning(push)
#pragma warning(disable:4201)
#include <d3d8.h>
#pragma warning(pop)
#include <cstdio>
#include <stdexcept>

namespace {
void require(bool condition,const char* message) {
    if(!condition) throw std::runtime_error(message);
}
void testGl(HWND window,bool enabled) {
    auto dc=GetDC(window);
    PIXELFORMATDESCRIPTOR format{};
    format.nSize=sizeof(format);
    format.nVersion=1;
    format.dwFlags=PFD_SUPPORT_OPENGL|PFD_DRAW_TO_WINDOW|PFD_DOUBLEBUFFER;
    format.iPixelType=PFD_TYPE_RGBA;
    format.cColorBits=32;
    require(SetPixelFormat(dc,ChoosePixelFormat(dc,&format),&format)!=FALSE,"WGL pixel format");
    auto context=wglCreateContext(dc);
    require(context && wglMakeCurrent(dc,context),"WGL context");
    auto module=LoadLibraryW(L".\\rsegl.dll");
    auto parameter=reinterpret_cast<decltype(&glTexParameterf)>(GetProcAddress(module,"glTexParameterf"));
    auto integer=reinterpret_cast<decltype(&glTexParameteri)>(GetProcAddress(module,"glTexParameteri"));
    require(parameter && integer,"MiniGL exports");
    std::printf("GL: %s\n",glGetString(GL_RENDERER));
    glBindTexture(GL_TEXTURE_2D,1);
    parameter(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_NEAREST);
    GLint filter{},level{};
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&filter);
    glGetTexParameteriv(GL_TEXTURE_2D,0x84FE,&level);
    require(filter==(enabled?GL_LINEAR_MIPMAP_LINEAR:GL_LINEAR_MIPMAP_NEAREST),"GL mip");
    require(level==(enabled?4:1),"GL AF");
    glBindTexture(GL_TEXTURE_2D,2);
    integer(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&filter);
    require(filter==GL_NEAREST && glGetError()==GL_NO_ERROR,"GL nearest");
    wglMakeCurrent(nullptr,nullptr);
    wglDeleteContext(context);
    ReleaseDC(window,dc);
}
void testD3d(HWND window,bool enabled) {
    auto module=LoadLibraryW(L".\\d3d8.dll");
    auto create=reinterpret_cast<decltype(&Direct3DCreate8)>(GetProcAddress(module,"Direct3DCreate8"));
    require(create!=nullptr,"D3D8 export");
    auto api=create(D3D_SDK_VERSION);
    require(api!=nullptr,"D3D8 factory");
    D3DPRESENT_PARAMETERS pp{};
    pp.Windowed=TRUE;
    pp.BackBufferWidth=128;
    pp.BackBufferHeight=128;
    pp.BackBufferFormat=D3DFMT_X8R8G8B8;
    pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.hDeviceWindow=window;
    IDirect3DDevice8* d{};
    require(SUCCEEDED(api->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&d)),"D3D8 device");
    auto check=[&](D3DTEXTURESTAGESTATETYPE key,DWORD value,DWORD expected) {
        DWORD result{};
        require(SUCCEEDED(d->SetTextureStageState(0,key,value)) &&
            SUCCEEDED(d->GetTextureStageState(0,key,&result)) && result==expected,"D3D8 filter");
    };
    check(D3DTSS_MINFILTER,D3DTEXF_LINEAR,enabled?D3DTEXF_ANISOTROPIC:D3DTEXF_LINEAR);
    check(D3DTSS_MIPFILTER,D3DTEXF_POINT,enabled?D3DTEXF_LINEAR:D3DTEXF_POINT);
    check(D3DTSS_MINFILTER,D3DTEXF_POINT,D3DTEXF_POINT);
    check(D3DTSS_MIPFILTER,D3DTEXF_NONE,D3DTEXF_NONE);
    d->Release();
    api->Release();
}
}

int main(int argc,char**) try {
    const bool enabled=argc>1;
    SetEnvironmentVariableA("RSE_AF",enabled?"4":"0");
    SetEnvironmentVariableA("RSE_MIPS",enabled?"1":"0");
    auto window=CreateWindowW(L"STATIC",L"Filters",WS_POPUP,0,0,128,128,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    require(window!=nullptr,"Test window");
    testGl(window,enabled);
    testD3d(window,enabled);
    DestroyWindow(window);
    std::printf("Filters passed: %s\n",enabled?"balanced":"default");
} catch(const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
