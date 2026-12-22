/**
 * Автономный конвертер RSE Skin. Записывает новый файл без изменения
 * установки. Не загружает библиотеки из каталогов игр. Необязательный JSON
 * для галереи содержит позиции и треугольники в пространстве модели.
 */
#define NOMINMAX
#include <windows.h>
#include "legacy.hpp"
#include "reconstruction.hpp"
#include "dialog.hpp"
#include <fstream>
#include <iostream>
#include <sstream>

namespace {
using namespace rse::skin;
namespace fs=std::filesystem;
Bytes load(const fs::path& path) {
    auto n=fs::file_size(path);
    check(n>0 && n<=64*1024*1024);
    std::ifstream f(path,std::ios::binary);
    Bytes data(n);
    if(!f.read(reinterpret_cast<char*>(data.data()),n))throw std::runtime_error("Read failed");
    return data;
}
void save(const fs::path& path,View data) {
    auto file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("Output exists or cannot be created");
    DWORD written{};
    bool ok=WriteFile(file,data.data(),DWORD(data.size()),&written,nullptr) && written==data.size();
    CloseHandle(file);
    if(!ok) {
        DeleteFileW(path.c_str());
        throw std::runtime_error("Write failed");
    }
}
void dump(std::ostream& log,const Surface& s) {
    log<<"{\"xyz\":[";
    for(size_t i=0;i<s.points.size();++i) {
        auto p=s.points[i];
        log<<(i?",":"")<<'['<<p.x<<','<<p.y<<','<<p.z<<']';
    }
    log<<"],\"tri\":[";
    for(size_t i=0;i<s.faces.size();++i) {
        auto f=s.faces[i];
        log<<(i?",":"")<<'['<<f[0]<<','<<f[1]<<','<<f[2]<<']';
    }
    log<<"]}";
}
}
/// Принимает исходную модель, новый путь и опционально путь JSON. При ошибке возвращает 1.
int wmain(int argc,wchar_t** argv) try {
    if(argc==5 && (!wcscmp(argv[1],L"--source") || !wcscmp(argv[1],L"--source-lit"))) {
        check(wcslen(argv[4])==1);
        return prepareSource(argv[2],argv[3],argv[4][0]-L'0',!wcscmp(argv[1],L"--source-lit"));
    }
    if(argc==4 && !wcscmp(argv[1],L"--texture2x")) {
        save(argv[3],texture2x(load(argv[2])));
        return 0;
    }
    if(argc==4 && (!wcscmp(argv[1],L"--reconstruct") || !wcscmp(argv[1],L"--smooth-only"))) {
        reconstructFile(argv[2],argv[3],!wcscmp(argv[1],L"--reconstruct"));
        return 0;
    }
    const bool hd=argc==5 && !wcscmp(argv[1],L"--prepare-hd");
    if(argc==5 && (hd || !wcscmp(argv[1],L"--prepare")||!wcscmp(argv[1],L"--scan"))) {
        check(wcslen(argv[4])==1);
        return prepare(argv[2],argv[3],argv[4][0]-L'0',hd || !wcscmp(argv[1],L"--prepare"),hd);
    }
    if(argc==5 && !wcscmp(argv[1],L"--dense")) {
        qualityLevel=4;
        ++argv;
        --argc;
    }
    if(argc!=1 && argc!=3 && argc!=4) {
        std::cerr<<"RSESkin input.{mdl,md2,md3,3ds,tan,skb,ogf,kfs,w3d} new-file [new-report.json]\n";
        return 2;
    }
    fs::path path,target;
    if(argc==1) {
        if(!selectModel(path,target))return 0;
    } else {
        path=argv[1]; target=argv[2];
        if(argc==4)check(!_wcsicmp(fs::path(argv[3]).extension().c_str(),L".json"));
    }
    auto data=load(path);
    auto ext=path.extension().wstring();
    check(!_wcsicmp(ext.c_str(),target.extension().c_str()));
    Report report;
    Bytes out;
    for(auto& ch:ext)ch=wchar_t(std::towlower(ch));
    if(legacyExtension(ext))out=legacy(data,ext,report);
    else if(!_wcsicmp(ext.c_str(),L".md3"))out=animatedMD3(data,report);
    else if(!_wcsicmp(ext.c_str(),L".3ds"))out=studio3ds(data,report);
    else if(!_wcsicmp(ext.c_str(),L".tan") || !_wcsicmp(ext.c_str(),L".skb"))out=ritual(data,report);
    else if(!_wcsicmp(ext.c_str(),L".md2") || (!_wcsicmp(ext.c_str(),L".mdl") && read<unsigned>(data,0)==0x4f504449))
        out=aliasModel(data,report);
    else if(!_wcsicmp(ext.c_str(),L".mdl"))out=studio(data,report);
    else if(!_wcsicmp(ext.c_str(),L".ogf"))out=xray(data,report);
    else if(!_wcsicmp(ext.c_str(),L".w3d"))out=westwood(data,report);
    else if(!_wcsicmp(ext.c_str(),L".kfs"))out=remedy(data,load(path.replace_extension(L".skd")),report);
    else throw std::runtime_error("Unsupported model format");
    if(report.empty() || data==out)throw std::runtime_error("No suitable geometry");
    save(target,out);
    if(argc==1)MessageBoxW(nullptr,target.c_str(),L"RSE Geometry · Copy saved",MB_OK|MB_ICONINFORMATION);
    std::ostringstream log;
    log<<'{';
    for(auto& rec:report) {
        std::cout<<rec.name<<": "<<rec.before.faces.size()<<" -> "<<rec.after.mesh.faces.size()
                 <<" triangles, "<<rec.after.moved<<" moved\n";
        if(argc!=4)continue;
        if(&rec!=&report.front())log<<',';
        log<<'"'<<rec.name<<"\":[";
        dump(log,rec.before);log<<',';dump(log,rec.after.mesh);log<<']';
    }
    if(argc==4) {
        log<<'}';
        auto json=log.str();
        save(argv[3],View(reinterpret_cast<const uint8_t*>(json.data()),json.size()));
    }
    return 0;
} catch(const std::exception& error) {
    if(argc==1)MessageBoxA(nullptr,error.what(),"RSE Geometry",MB_OK|MB_ICONERROR);
    std::cerr<<error.what()<<"\n";
    return 1;
}
