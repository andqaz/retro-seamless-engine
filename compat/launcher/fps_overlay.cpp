/**
 * Показывает частоту успешных Present модулей RSE. Если движок не отдаёт
 * счётчик, измеряет частоту оконного захвата с отдельной пометкой CAP.
 * Окно привязано к игре, прозрачно для мыши и не принимает фокус.
 */
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include "fps_overlay.hpp"
#include "window_enhance.hpp"
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"gdi32.lib")

namespace rse {
namespace {
using namespace winrt;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;

// Открываем память только на чтение. Счётчик не зависит от записи CSV.
struct Presents {
    handle mapping;
    const volatile DWORD* count{};
    ~Presents(){if(count)UnmapViewOfFile(const_cast<DWORD*>(count));}
    bool connect(unsigned pid) {
        if(count)return true;
        auto name=L"Local\\RSE.Present."+std::to_wstring(pid);
        mapping.attach(OpenFileMappingW(FILE_MAP_READ,FALSE,name.c_str()));
        if(mapping)count=static_cast<const volatile DWORD*>(MapViewOfFile(mapping.get(),FILE_MAP_READ,0,0,sizeof(DWORD)));
        return count!=nullptr;
    }
};

// Для игры без оконного фильтра считаем поступления кадров без чтения пикселей на CPU.
struct FrameEvents {
    Direct3D11CaptureFramePool pool{nullptr};
    GraphicsCaptureSession session{nullptr};
    std::shared_ptr<std::atomic<unsigned>> count=std::make_shared<std::atomic<unsigned>>(0);
    Direct3D11CaptureFramePool::FrameArrived_revoker hook;
    void open(HWND window) {
        GraphicsCaptureItem item{nullptr};
        auto factory=get_activation_factory<GraphicsCaptureItem,IGraphicsCaptureItemInterop>();
        check_hresult(factory->CreateForWindow(window,guid_of<GraphicsCaptureItem>(),put_abi(item)));
        com_ptr<ID3D11Device> device;
        check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,nullptr));
        com_ptr<::IInspectable> raw;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device.as<IDXGIDevice>().get(),raw.put()));
        pool=Direct3D11CaptureFramePool::CreateFreeThreaded(raw.as<Direct3D11::IDirect3DDevice>(),
            DirectXPixelFormat::B8G8R8A8UIntNormalized,2,item.Size());
        hook=pool.FrameArrived(auto_revoke,[total=count](auto const& sender,auto const&) noexcept {
            try { if(sender.TryGetNextFrame())++*total; }
            catch(const hresult_error&){OutputDebugStringW(L"RSE FPS: capture ended\n");}
        });
        session=pool.CreateCaptureSession(item);
        session.IsCursorCaptureEnabled(false);
        session.StartCapture();
    }
    ~FrameEvents(){
        hook.revoke();
        try { if(session)session.Close(); if(pool)pool.Close(); }
        catch(const hresult_error&){OutputDebugStringW(L"RSE FPS: capture already closed\n");}
    }
};

// У окна нет владельца в чужом потоке. Иначе завершение сеанса
// может ждать сообщения от уже остановленного игрового окна.
LRESULT CALLBACK paintBadge(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_NCHITTEST)return HTTRANSPARENT;
    if(message!=WM_PAINT)return DefWindowProcW(window,message,wp,lp);
    PAINTSTRUCT paint{};
    auto dc=BeginPaint(window,&paint);
    RECT area{};
    GetClientRect(window,&area);
    SetDCBrushColor(dc,RGB(15,21,27));
    FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetTextColor(dc,RGB(115,245,192));
    SetBkMode(dc,TRANSPARENT);
    wchar_t label[48]{};
    GetWindowTextW(window,label,48);
    DrawTextW(dc,label,-1,&area,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
    EndPaint(window,&paint);
    return 0;
}

struct Badge {
    HWND hwnd{};
    std::wstring previous;
    ~Badge(){if(hwnd)DestroyWindow(hwnd);}
    void show(HWND target,const std::wstring& text){
        POINT origin{};
        if(!ClientToScreen(target,&origin))return;
        if(!hwnd){
            WNDCLASSW wc{};
            wc.hInstance=GetModuleHandleW(nullptr);
            wc.lpfnWndProc=paintBadge;
            wc.lpszClassName=L"RSE.FrameRate";
            if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw_last_error();
            hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
                wc.lpszClassName,L"",WS_POPUP,0,0,132,28,nullptr,nullptr,wc.hInstance,nullptr);
            check_bool(hwnd!=nullptr);
            check_bool(SetLayeredWindowAttributes(hwnd,0,235,LWA_ALPHA));
        }
        if(previous!=text){
            SetWindowTextW(hwnd,text.c_str());
            InvalidateRect(hwnd,nullptr,FALSE);
            previous=text;
        }
        SetWindowPos(hwnd,HWND_TOPMOST,origin.x+10,origin.y+10,0,0,SWP_NOSIZE|SWP_SHOWWINDOW|SWP_NOACTIVATE);
    }
};

void monitor(std::stop_token token,unsigned pid,const WindowEnhancer& output,bool filtering) {
    Presents native;
    while(!token.stop_requested()){
        DWORD owner{};
        auto target=GetForegroundWindow();
        GetWindowThreadProcessId(target,&owner);
        if(owner!=pid || IsIconic(target)){Sleep(100);continue;}
        Badge badge;
        std::unique_ptr<FrameEvents> events;
        auto start=GetTickCount64();
        bool direct=native.connect(pid);
        if(!direct && !filtering){
            events=std::make_unique<FrameEvents>();
            events->open(target);
        }
        auto read=[&]()->unsigned {
            if(direct)return *native.count;
            return events?events->count->load():output.frames.load();
        };
        auto last=read();
        std::wstring text=L"FPS ...";
        while(!token.stop_requested() && GetForegroundWindow()==target && !IsIconic(target)){
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))DispatchMessageW(&msg);
            if(!direct && native.connect(pid))break;
            auto now=GetTickCount64();
            if(now-start>=1000){
                auto current=read();
                auto fps=((current-last)*1000ULL+(now-start)/2)/(now-start);
                text=std::to_wstring(fps)+(direct?L" FPS":L" FPS (CAP)");
                last=current;
                start=now;
            }
            badge.show(target,text);
            MsgWaitForMultipleObjects(0,nullptr,FALSE,80,QS_ALLINPUT);
        }
    }
}
}

void FpsOverlay::follow(unsigned pid,const WindowEnhancer& output,bool filtering) {
    if(current==pid)return;
    stop();
    if(!pid)return;
    current=pid;
    worker=std::jthread([pid,&output,filtering](std::stop_token token){
        try {
            winrt::init_apartment();
            try { monitor(token,pid,output,filtering); }
            catch(...) {winrt::uninit_apartment();throw;}
            winrt::uninit_apartment();
        }
        catch(...){OutputDebugStringW(winrt::to_message().c_str());}
    });
}
void FpsOverlay::stop() {
    worker=std::jthread{};
    current=0;
}
}
