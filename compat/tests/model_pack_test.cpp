/**
 * Тестовая точка входа для синтетических PAK и PK3.
 * Выполняет штатную подготовку без загрузки игровых DLL и запуска игр.
 */
#define NOMINMAX
#include <windows.h>
#include <winrt/base.h>
#include "../launcher/preparation.hpp"
#include <iostream>
#include <cmath>
#include "../launcher/model_data.hpp"

namespace {
// Замкнутая двупирамида с UV-швом должна менять опорные вершины
// и сохранять целостность сетки при переносе второй позы.
bool closedSurface() {
    using namespace rse::mesh;
    Model m;
    constexpr unsigned sides=16;
    for(float dz:{0.f,2.f}) {
        auto& pose=m.poses.emplace_back();
        pose.push_back({{0,0,dz+1},{0,0,1}});
        pose.push_back({{0,0,dz-1},{0,0,-1}});
        for(unsigned i=0;i<=sides;++i) {
            float a=6.2831853f*float(i%sides)/sides;
            pose.push_back({{std::cos(a),std::sin(a),dz},{std::cos(a),std::sin(a),0}});
        }
    }
    m.uv.resize(sides+3);
    for(unsigned i=0;i<sides;++i) {
        Corner a{i+2,i+2},b{i+3,i+3};
        m.faces.push_back({Corner{0,0},a,b});
        m.faces.push_back({Corner{1,1},b,a});
    }
    if(!tessellate(m,true) || m.faces.size()!=128) return false;
    if(m.poses[0][0].point.z>=1.f || m.poses[0][2].point.x!=m.poses[0][18].point.x) return false;
    for(size_t i=0;i<m.uv.size();++i) {
        const auto delta=m.poses[1][i].point-m.poses[0][i].point;
        if(delta.x!=0 || delta.y!=0 || delta.z!=2.f) return false;
    }
    return true;
}

// Две позы цилиндрического участка с общей хордой. Истинная высота
// дуги известна, поэтому проверяем не только рост числа треугольников.
bool roundedSurface() {
    using namespace rse::mesh;
    Model m;
    m.uv={{0,0},{1,1},{0,1},{1,0}};
    m.faces={Face{{{0,0},{1,1},{2,2}}},Face{{{1,1},{0,0},{3,3}}}};
    for(float z:{0.f,2.f}) {
        const float h=std::sqrt(.84f);
        m.poses.push_back({{{-.4f,0,z+h},{-.4f,0,h}},{{.4f,0,z+h},{.4f,0,h}},
                           {{0,1,z+1},{0,0,1}},{{0,-1,z+1},{0,0,1}}});
    }
    // Разные стороны шва используют разные индексы, но совпадающие позиции.
    auto welded=m;
    for(auto& pose:welded.poses) {
        pose.push_back(pose[0]);
        pose.push_back(pose[1]);
    }
    welded.uv.push_back({.8f,.5f});
    welded.uv.push_back({.6f,.9f});
    welded.faces[1]={Corner{5,5},Corner{4,4},Corner{3,3}};
    auto moving=welded;
    moving.poses[1][5].point.x+=.1f;
    if(tessellate(moving,true) || !tessellate(welded,true) || welded.uv.size()!=8 ||
       welded.uv[6]==welded.uv[7] || welded.faces.size()!=4) return false;
    for(auto& pose:welded.poses) {
        auto gap=pose[6].point-pose[7].point;
        if(gap.x!=0 || gap.y!=0 || gap.z!=0) return false;
    }
    auto seam=m;
    seam.uv.push_back({.2f,.8f});
    seam.faces[1][1].uv=4;
    if(refine(seam,1) || !refine(m,1) || m.faces.size()!=4) return false;
    for(unsigned i=0;i<2;++i) {
        const auto& v=m.poses[i].back();
        if(std::abs(v.point.z-(1.f+2.f*i))>1e-5f || v.normal.z<.999f) return false;
    }
    return true;
}
}

int wmain(int argc,wchar_t** argv) try {
    if(argc!=3) return 2;
    if(!roundedSurface() || !closedSurface()) return 7;
    winrt::init_apartment();
    const bool md3=std::wstring_view(argv[2])==L"md3";
    rse::CopyProgress progress;
    progress.cancel=true;
    try {
        rse::prepareModels(argv[1],md3,progress);
        return 3;
    } catch(const winrt::hresult_canceled&) {
        progress.cancel=false;
    }
    rse::prepareModels(argv[1],md3,progress);
    std::cout<<progress.models<<"\n";
    return 0;
} catch(const std::invalid_argument&) {
    return 4;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 5;
} catch(const winrt::hresult_error& e) {
    std::wcerr<<e.message().c_str()<<L"\n";
    return 6;
}
