/**
 * Изолированные проверки широкого вывода, пауз, выхода и статистики.
 * Создаётся только невидимое служебное окно текущего тестового процесса.
 */
#include "../frame_clock.hpp"
#include "../window_events.hpp"
#include "../../src/rse/d3d.hpp"
#include "../wide7.hpp"
#include "../launcher/display.hpp"
#include "../launcher/analysis.hpp"
#include <fstream>
#include <stdexcept>

/// Проверяет условие также при сборке с NDEBUG.
static void require(bool ok) {
    if (!ok) throw std::runtime_error("Compatibility check failed");
}

int main() try {
    constexpr rse::Extent desktop{2560,1440};
    const auto classic=rse::output(desktop,{}, {4,3},true);
    require(classic.width==1920 && classic.height==1440);
    const auto wide=rse::output(desktop,{1920,1080},{16,9},false);
    require(wide.width==1920 && wide.height==1080);
    for(auto mode:rse::resolutions) for(auto ratio:rse::ratios) {
        const auto fitted=rse::output(desktop,mode,ratio,true);
        require(fitted.width>0 && fitted.width<=desktop.width && fitted.height>0 && fitted.height<=desktop.height);
        require(fitted.width%2==0 && fitted.height%2==0);
        auto target=ratio.width?ratio:mode.width?mode:desktop;
        require(std::abs(fitted.width*target.height-fitted.height*target.width)<2*std::max(target.width,target.height));
    }
    WideOutput output;
    require(output.configure(1920,1440,2560,1440,true)==2560);
    require(output.inset()==320);
    unsigned clear[]={RD_CLEAR,3,0,0,0,0,0,1920,1440,12,15,40,60};
    output.adjust(clear);
    require(clear[5]==0 && clear[7]==2560 && clear[8]==1440);
    require(clear[9]==332 && clear[11]==360);
    unsigned projection[18]={RD_TRANSFORM,D3DTS_PROJECTION};
    projection[2]=std::bit_cast<unsigned>(1.f);
    projection[7]=std::bit_cast<unsigned>(1.3333333f);
    output.adjust(projection);
    require(std::bit_cast<float>(projection[2])==.75f);
    require(std::bit_cast<float>(projection[7])==1.3333333f);
    unsigned vp[]={RD_VIEWPORT,0,0,1920,1440,0,0};
    output.adjust(vp);
    require(vp[3]==2560 && vp[4]==1440);
    unsigned query[21]={RD_QUERY,RD_TRANSFORM,D3DTS_PROJECTION,0,64};
    std::copy_n(projection+2,16,query+5);
    output.restore(query);
    require(std::bit_cast<float>(query[5])==1.f);
    unsigned viewQuery[11]={RD_QUERY,RD_VIEWPORT,0,0,24,0,0,2560,1440};
    output.restore(viewQuery);
    require(viewQuery[7]==1920 && viewQuery[8]==1440);
    unsigned fvf[]={RD_FVF,D3DFVF_XYZRHW};
    output.adjust(fvf);
    unsigned vertices[]={RD_DRAW,D3DPT_POINTLIST,2,0,0,0,0,std::bit_cast<unsigned>(960.f),0,0,0};
    output.adjust(vertices);
    require(std::bit_cast<float>(vertices[3])==320.f);
    require(std::bit_cast<float>(vertices[7])==1280.f);
    require(output.configure(1920,1440,2560,1440,false)==1920);
    require(output.inset()==0);
    HWND window=CreateWindowW(L"STATIC",L"RSE lifecycle check",WS_POPUP,0,0,40,40,nullptr,nullptr,GetModuleHandle(nullptr),nullptr);
    rse::DisplayEvents events;
    require(window && events.attach(window));
    SendMessageW(window,WM_ACTIVATEAPP,FALSE,0);
    SendMessageW(window,WM_CLOSE,0,0);
    require(!IsWindow(window));
    MSG msg{};
    require(PeekMessageW(&msg,nullptr,WM_QUIT,WM_QUIT,PM_REMOVE) && msg.message==WM_QUIT);
    const auto file=std::filesystem::path(L"component-frames.csv");
    std::ofstream(file)<<"frame,ms\n1,10\n2,20\n3,60\n4,NaN\n5,0\n6,8";
    auto stats=analyze(file,0);
    require(stats.samples.size()==3 && stats.stalls==1 && stats.p95==60 && stats.median==20);
    require(analyze(file,2).fps==25);
    std::filesystem::remove(file);
    std::puts("Projection, viewport, cursor, WM_CLOSE, WM_QUIT and CSV checks passed");
} catch (const std::exception &error) {
    std::fprintf(stderr,"%s\n",error.what());
    return 1;
}
