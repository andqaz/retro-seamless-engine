/**
 * Windows Graphics Capture для оконных SDR-игр. Слой принадлежит игре,
 * остаётся над её клиентской областью и не забирает фокус.
 */
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include "window_enhance.hpp"
#include "capture_timer.hpp"
#include "frame_pair.hpp"
#include "../enhance/d3d11.hpp"
#pragma comment(lib,"dwmapi.lib")
#ifdef RSE_PRESENT_PROBE
#include "../tests/present_probe.hpp"
#endif

namespace {
using namespace winrt;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;

HWND activeGame(unsigned pid) {
    auto window=GetForegroundWindow();
    DWORD owner{};
    GetWindowThreadProcessId(window,&owner);
    return owner==pid && window && !IsIconic(window) && IsWindowVisible(window)
        && !(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) ? window : nullptr;
}

/// До первого кадра игра может остаться за лаунчером. Выбираем самое
/// большое видимое окно её процесса, исключая служебные панели и диалоги.
HWND initialTarget(unsigned pid) {
    if(auto active=activeGame(pid))return active;
    struct Search { DWORD pid; HWND target{}; long long area{}; } state{pid};
    EnumWindows([](HWND w,LPARAM data)->BOOL {
        auto& search=*reinterpret_cast<Search*>(data);
        DWORD owner{};
        GetWindowThreadProcessId(w,&owner);
        if(owner!=search.pid || !IsWindowVisible(w) || IsIconic(w) ||
           (GetWindowLongPtrW(w,GWL_EXSTYLE)&WS_EX_TOOLWINDOW))return TRUE;
        RECT rect{};
        wchar_t kind[64]{};
        if(!GetClientRect(w,&rect) || rect.right<320 || rect.bottom<200 ||
           !GetClassNameW(w,kind,64) || !wcscmp(kind,L"#32770"))return TRUE;
        const auto area=1LL*rect.right*rect.bottom;
        if(area>search.area){search.area=area;search.target=w;}
        return TRUE;
    },reinterpret_cast<LPARAM>(&state));
    return state.target;
}

/// Переводит запущенную в окне игру в полноэкранное окно на её мониторе.
/// Только для профилей с управляемым размером. Не трогаем диалоги и заставки.
bool fitMonitor(HWND window,bool adjust) {
    RECT client{};
    const LONG_PTR style=GetWindowLongPtrW(window,GWL_STYLE);
    if(!GetClientRect(window,&client) || client.right<640 || client.bottom<480) return false;
    if(!adjust && !(style&WS_CAPTION))return false;
    // SDL создаёт и окна фиксированного размера. Не разворачиваем диалоги вместо игры.
    if(!adjust && !(style&WS_THICKFRAME)){
        wchar_t name[64]{};
        if(!GetClassNameW(window,name,64) || wcsncmp(name,L"SDL",3)!=0)return false;
    }
    MONITORINFO info{};
    info.cbSize=sizeof(info);
    if(!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info)) return false;
    auto rect=info.rcMonitor;
    // При точном совпадении с монитором драйвер может вывести swap chain
    // напрямую, минуя DWM. Одна строка за пределами экрана сохраняет композицию.
    ++rect.bottom;
    auto flags=SWP_NOACTIVATE|SWP_NOZORDER|SWP_FRAMECHANGED|SWP_ASYNCWINDOWPOS;
    if(adjust) {
        // После WM_NCCALCSIZE корректируем границы по реальной клиентской области.
        RECT outer{};
        if(!GetWindowRect(window,&outer)) return false;
        MapWindowPoints(window,nullptr,reinterpret_cast<POINT*>(&client),2);
        if(EqualRect(&rect,&client)) return false;
        rect.left+=outer.left-client.left;
        rect.top+=outer.top-client.top;
        rect.right+=outer.right-client.right;
        rect.bottom+=outer.bottom-client.bottom;
    } else if(!SetWindowLongPtrW(window,GWL_STYLE,(style&~WS_OVERLAPPEDWINDOW)|WS_POPUP)) return false;
    if(SetWindowPos(window,nullptr,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,flags)) return true;
    SetWindowLongPtrW(window,GWL_STYLE,style);
    return false;
}

struct Region {
    RECT client{};
    D3D11_BOX box{};
    bool update(HWND window,int width,int height) {
        RECT bounds{};
        if(!GetClientRect(window,&client) || FAILED(DwmGetWindowAttribute(window,
            DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof(bounds)))) return false;
        MapWindowPoints(window,nullptr,reinterpret_cast<POINT*>(&client),2);
        LONG w=client.right-client.left,h=client.bottom-client.top;
        LONG x=width==w?0:client.left-bounds.left,y=height==h?0:client.top-bounds.top;
        if(w<64 || h<64 || x<0 || y<0 || x+w>width || y+h>height) return false;
        box={UINT(x),UINT(y),0,UINT(x+w),UINT(y+h),1};
        return true;
    }
};

/// После выбора окна продолжаем захват при Alt+Tab. Другое игровое окно
/// того же процесса требует нового сеанса, например при переходе из меню.
bool captureTarget(HWND window,unsigned pid) {
    DWORD owner{};
    GetWindowThreadProcessId(window,&owner);
    if(owner!=pid || !IsWindowVisible(window) || IsIconic(window))return false;
    auto foreground=activeGame(pid);
    return !foreground || foreground==window;
}

struct Overlay {
    HWND handle{};
    ~Overlay() { if(handle) DestroyWindow(handle); }
    // Привязка к игровому окну сохраняет порядок при повторной активации
    // Direct3D. При переключении задач слой уходит на фон вместе с игрой.
    void create(const RECT& area,HWND owner) {
        handle=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
            L"STATIC",L"RSE Enhance",WS_POPUP,area.left,area.top,area.right-area.left,
            area.bottom-area.top,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
        check_bool(handle!=nullptr);
        check_bool(SetLayeredWindowAttributes(handle,0,255,LWA_ALPHA));
    }
};

void capture(std::stop_token token,unsigned pid,HWND window,rse::FrameOptions options,
             std::atomic<unsigned>& frames,std::atomic<bool>& visible,std::atomic<unsigned>& rate,std::atomic<bool>& requested,rse::WindowEnhancer& state) {
    auto factory=get_activation_factory<GraphicsCaptureItem,IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    check_hresult(factory->CreateForWindow(window,guid_of<GraphicsCaptureItem>(),put_abi(item)));
    auto size=item.Size();
    Region region;
    if(!region.update(window,size.Width,size.Height)) return;
    auto visibleArea=[&](Region& area) {
        if(!options.borderless) return;
        MONITORINFO monitor{};
        monitor.cbSize=sizeof(monitor);
        if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor) &&
           area.client.top==monitor.rcMonitor.top && area.client.bottom==monitor.rcMonitor.bottom+1) {
            --area.client.bottom;
            --area.box.bottom;
        }
    };
    visibleArea(region);
    Overlay overlay;
    overlay.create(region.client,window);
    com_ptr<ID3D11Device> device;
    check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,nullptr));
    com_ptr<::IInspectable> raw;
    check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device.as<IDXGIDevice>().get(),raw.put()));
    auto graphics=raw.as<Direct3D11::IDirect3DDevice>();
    rse::enhance::Output output(device.get(),overlay.handle,region.box.right-region.box.left,
        region.box.bottom-region.box.top,options.detail*.01f,options.color*.01f,
        options.edges*.01f,options.recovery*.01f,options.light*.01f,options.split,options.surface*.01f,options.glow*.01f,options.atmosphere*.01f,options.geometry*.01f,options.reconstruction,options.lumen2,options.localLights);
    state.reconstruction=options.reconstruction==2 && !output.hasHistory()?1:options.reconstruction;
    auto pool=Direct3D11CaptureFramePool::CreateFreeThreaded(graphics,
        DirectXPixelFormat::B8G8R8A8UIntNormalized,2,size);
    auto ready=std::make_shared<handle>(CreateEventW(nullptr,FALSE,FALSE,nullptr));
    check_bool(bool(*ready));
    auto subscription=pool.FrameArrived(auto_revoke,[ready](auto&&,auto&&){SetEvent(ready->get());});
    auto session=pool.CreateCaptureSession(item);
    session.IsCursorCaptureEnabled(false);
    session.StartCapture();
    rse::FramePair pair;
    auto finish=[&](bool wait){
        try {
            if(pair.finish(wait)) { ++state.saved; state.saveError=false; }
        } catch(...) { state.saveError=true; }
    };
    auto snapshot=[&](ID3D11DeviceContext* context,ID3D11Texture2D* before,ID3D11Texture2D* after){
        try {
            auto caption="D3D11 | Sharpness "+std::to_string(options.detail)+" | Color "+std::to_string(options.color)+
                " | Edges "+std::to_string(options.edges)+" | Recovery "+std::to_string(options.recovery)+
                " | Light "+std::to_string(options.light)+
                " | Surface "+std::to_string(options.surface)+" | Glow "+std::to_string(options.glow)+
                " | Atmosphere "+std::to_string(options.atmosphere)+" | Geometry "+std::to_string(options.geometry)+" | Reconstruction "+std::to_string(state.reconstruction.load())+(output.usedNeural()?" | Neural":"")+
                (output.usedNeural() && (options.recovery>0 || options.surface>0)?" | RGB generator":"");
            if(options.lumen2 && output.usedNeural())caption+=" | Lumen 2 Screen";
            pair.save(context,before,after,options.directory,caption);
        } catch(...) { state.saveError=true; }
    };
    rse::CaptureTimer timing(pid);
    bool held=false,wasActive=false;
    ULONGLONG retryAt=0;
    auto last=GetTickCount64(),sample=last;
    unsigned count=0;
    rate=0;
    // Не показываем старый или частично заполненный буфер при смене режима.
    unsigned settling=options.borderless?4u:0u;
    while(!token.stop_requested() && captureTarget(window,pid)) {
        finish(false);
        const bool focused=GetForegroundWindow()==window;
        timing.active(focused);
        bool down=focused && (GetAsyncKeyState(VK_CONTROL)&0x8000) && (GetAsyncKeyState(VK_F10)&0x8000);
        if(down && !held) requested=true;
        held=down;
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        Region current;
        if(!current.update(window,size.Width,size.Height)) break;
        visibleArea(current);
        if(current.box.right-current.box.left!=region.box.right-region.box.left ||
           current.box.bottom-current.box.top!=region.box.bottom-region.box.top) break;
        // При перемещении достаточно сдвинуть вывод без пересоздания ресурсов GPU.
        if(!EqualRect(&region.client,&current.client)) {
            check_bool(SetWindowPos(overlay.handle,nullptr,current.client.left,current.client.top,0,0,
                SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE));
        }
        region=current;
        if(!focused)wasActive=false;
        if(WaitForSingleObject(ready->get(),12)!=WAIT_OBJECT_0) {
            // При остановке источника показываем живое окно, а не застывший кадр.
            if(visible && focused && wasActive && GetTickCount64()-last>500) {
                ShowWindow(overlay.handle,SW_HIDE);
                visible=false;
                rate=0;
                count=0;
            }
            continue;
        }
        auto frame=pool.TryGetNextFrame();
        if(!frame) continue;
        // В очереди два буфера. Если второй уже готов, первый устарел.
        if(auto newer=pool.TryGetNextFrame()) frame=std::move(newer);
        auto content=frame.ContentSize();
        if(content.Width!=size.Width || content.Height!=size.Height) break;
        com_ptr<ID3D11Texture2D> texture;
        auto access=frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        check_hresult(access->GetInterface(IID_PPV_ARGS(texture.put())));
        if(!captureTarget(window,pid)) break;
        // В полноэкранном режиме захват иногда постоянно выдаёт чёрный цвет.
        // Проверяем небольшой фрагмент только при запуске или после остановки кадров.
        if(!visible) {
            auto now=GetTickCount64();
            if(now<retryAt) continue;
            if(!rse::hasFrameContent(device.get(),texture.get(),region.box)) {
                retryAt=now+250;
                continue;
            }
        }
        if(settling) { --settling; continue; }
        bool take=requested.exchange(false) && !options.split && !options.directory.empty();
        if(!(take?output.draw(texture.get(),region.box,snapshot):output.draw(texture.get(),region.box))) continue;
        // Не поднимаем пару окон поверх другой программы. При возврате
        // восстанавливаем порядок даже если игра сама подняла свой HWND.
        const bool active=GetForegroundWindow()==window;
        const bool show=!visible || !IsWindowVisible(overlay.handle);
        if(show || (active && !wasActive)) {
            UINT flags=SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW;
            if(!active)flags|=SWP_NOZORDER;
            check_bool(SetWindowPos(overlay.handle,HWND_TOP,0,0,0,0,flags));
            sample=GetTickCount64();
            visible=true;
        }
        wasActive=active;
        state.reconstruction=options.reconstruction==2 && !output.usedTemporal()?1:options.reconstruction;
        state.neural=output.usedNeural();
        state.width=region.box.right-region.box.left;
        state.height=region.box.bottom-region.box.top;
#ifdef RSE_PRESENT_PROBE
        if(take)rse::test::presented(window,overlay.handle,region.client,options.directory,state.saved.load());
#endif
        ++frames;
        last=GetTickCount64();
        ++count;
        if(last-sample>=1000) {
            rate=static_cast<unsigned>((count*1000ULL+(last-sample)/2)/(last-sample));
            sample=last;
            count=0;
        }
    }
    visible=false;
    // Отписка после Close у закрытого пула может завершить процесс в деструкторе revoker.
    subscription.revoke();
    session.Close();
    pool.Close();
    finish(true);
}
}

void rse::WindowEnhancer::start(unsigned pid,FrameOptions options) {
    stop();
    reconstruction=0;
    neural=false;
    frames=saved=0;
    saveError=requested=false;
    failure=0;
    worker=std::jthread([this,pid,options](std::stop_token token){
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            HWND fitted{},failedWindow{};
            unsigned retries=0;
            while(!token.stop_requested()) {
                if(auto target=initialTarget(pid)) {
                    if(options.borderless && fitted!=target) {
                        // Игра создаёт окно до инициализации рендера. Сначала ждём
                        // стабилизации размера, затем один раз подгоняем окно.
                        RECT before{},after{};
                        GetClientRect(target,&before);
                        Sleep(280);
                        if(initialTarget(pid)!=target || !GetClientRect(target,&after) ||
                           !EqualRect(&before,&after) || after.right<640 || after.bottom<480) continue;
                        if(fitMonitor(target,false)) {
                            Sleep(220);
                            if(initialTarget(pid)!=target) continue;
                            fitMonitor(target,true);
                            Sleep(180);
                        }
                        fitted=target;
                        continue;
                    }
                    if(target!=failedWindow){
                        retries=0;
                        failedWindow=target;
                    }
                    try {
                        // Даже после долгого сброса устройства повторяем попытки.
                        if(retries>=3){
                            for(int i=0;i<10 && !token.stop_requested() && initialTarget(pid)==target;++i)Sleep(100);
                            if(token.stop_requested() || initialTarget(pid)!=target)continue;
                        }
                        failure=0;
                        capture(token,pid,target,options,frames,visible,rate,requested,*this);
                        retries=0;
                    }
                    catch(const winrt::hresult_error& error) {
                        visible=false;
                        if(initialTarget(pid)==target){
                            // На смене заставки движок может пересоздать поверхность захвата.
                            failure=error.code().value;
                            if(retries<3)++retries;
                            Sleep(180);
                        }
                    }
                }else failedWindow=nullptr;
                Sleep(60);
            }
            winrt::uninit_apartment();
        } catch(...) { failure=winrt::to_hresult().value; }
        visible=false;
    });
}
void rse::WindowEnhancer::stop() {
    worker=std::jthread{};
}
std::wstring rse::WindowEnhancer::status() const {
    if(auto hr=failure.load()) {
        wchar_t msg[96]{};
        swprintf_s(msg,L"Window filter unavailable (0x%08lX). Showing original.",static_cast<unsigned long>(hr));
        return msg;
    }
    if(!worker.joinable()) return L"";
    std::wstring text=visible?L"Filtering":L"Waiting for game window";
    if(visible && reconstruction.load()==2) text+=L" · Temporal";
    if(visible && reconstruction.load()==3) text+=L" · Pixel grid";
    if(visible && reconstruction.load()==1) text+=L" · Spatial";
    if(visible && neural) text+=L" · RSE Neural";
    if(auto fps=rate.load(); visible && fps) text+=L" · "+std::to_wstring(fps)+L" filter FPS";
    if(saveError) text+=L" · Could not save comparison";
    else if(saved) text+=L" · Saved "+std::to_wstring(saved.load());
    return text+L" · "+std::to_wstring(frames.load())+L" frames";
}
