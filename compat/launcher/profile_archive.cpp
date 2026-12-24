/**
 * Чтение и запись .rseprofile средствами RSE и Windows Imaging Component.
 * Принимает только канонический ZIP, создаваемый лаунчером, без вложенных путей.
 */
#define NOMINMAX
#include "profile_archive.hpp"
#include "model_zip.hpp"
#include <winrt/base.h>
#include <wincodec.h>
#include <fstream>
#pragma comment(lib,"windowscodecs.lib")
#pragma comment(lib,"ole32.lib")

namespace rse::profiles {
using namespace mesh;
namespace fs=std::filesystem;
namespace {
constexpr size_t imageLimit=12u<<20, jsonLimit=512u<<10;
constexpr unsigned maxEdge=8192;
constexpr uint64_t maxPixels=20000000;

Bytes readFile(const fs::path& file,size_t limit) {
    std::ifstream input(file,std::ios::binary|std::ios::ate);
    auto n=input.tellg();
    check(n>0 && size_t(n)<=limit);
    Bytes bytes(static_cast<size_t>(n));
    input.seekg(0);
    check(bool(input.read(reinterpret_cast<char*>(bytes.data()),bytes.size())));
    return bytes;
}

const wchar_t* validate(Bytes& bytes) {
    check(!bytes.empty() && bytes.size()<=imageLimit);
    using namespace winrt;
    com_ptr<IWICImagingFactory> factory;
    check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put())));
    com_ptr<IWICStream> stream;
    check_hresult(factory->CreateStream(stream.put()));
    check_hresult(stream->InitializeFromMemory(bytes.data(),DWORD(bytes.size())));
    com_ptr<IWICBitmapDecoder> decoder;
    check_hresult(factory->CreateDecoderFromStream(stream.get(),nullptr,WICDecodeMetadataCacheOnDemand,decoder.put()));
    GUID type{};
    check_hresult(decoder->GetContainerFormat(&type));
    check(type==GUID_ContainerFormatPng || type==GUID_ContainerFormatJpeg);
    com_ptr<IWICBitmapFrameDecode> frame;
    check_hresult(decoder->GetFrame(0,frame.put()));
    UINT w{},h{};
    check_hresult(frame->GetSize(&w,&h));
    check(w && h && w<=maxEdge && h<=maxEdge && uint64_t(w)*h<=maxPixels);
    com_ptr<IWICBitmap> pixels;
    check_hresult(factory->CreateBitmapFromSource(frame.get(),WICBitmapCacheOnLoad,pixels.put()));
    return type==GUID_ContainerFormatPng?L".png":L".jpg";
}

std::wstring uniqueName() {
    GUID id{};
    winrt::check_hresult(CoCreateGuid(&id));
    wchar_t name[40]{};
    check(StringFromGUID2(id,name,40)==39);
    return std::wstring(name+1,36);
}

void publish(const fs::path& file,View data) {
    auto tmp=file.parent_path()/(uniqueName()+L".tmp");
    HANDLE handle=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle==INVALID_HANDLE_VALUE)winrt::throw_last_error();
    DWORD written{};
    bool ok=WriteFile(handle,data.data(),DWORD(data.size()),&written,nullptr) && written==data.size() && FlushFileBuffers(handle);
    CloseHandle(handle);
    if(!ok || !MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        throw winrt::hresult_error(E_FAIL,L"Cannot save profile.");
    }
}
}

Bytes image(const fs::path& path) {
    auto bytes=readFile(path,imageLimit);
    validate(bytes);
    return bytes;
}

void cacheImage(const fs::path& file,Bytes& bytes) {
    validate(bytes);
    fs::create_directories(file.parent_path());
    publish(file,bytes);
}

fs::path iconPath(const fs::path& root,unsigned id) {
    return root/(L"steam-"+std::to_wstring(id)+L"-icon.jpg");
}

void storeIcon(const fs::path& root,unsigned id,Bytes& bytes) {
    check(id && std::wstring_view(validate(bytes))==L".jpg");
    fs::create_directories(root);
    publish(iconPath(root,id),bytes);
}

std::wstring install(const fs::path& root,Bytes& bytes) {
    auto name=uniqueName()+validate(bytes);
    fs::create_directories(root);
    publish(root/name,bytes);
    return name;
}

Archive Archive::open(const fs::path& file) {
    auto bytes=readFile(file,2*imageLimit+jsonLimit+1024);
    Archive result;
    ModelZip canonical;
    size_t pos=0;
    while(read<uint32_t>(bytes,pos)==0x04034b50u) {
        check(canonical.count<3);
        auto length=read<uint32_t>(bytes,pos+18);
        auto nameLength=read<uint16_t>(bytes,pos+26);
        auto raw=slice(bytes,pos+30,nameLength);
        std::string name(raw.begin(),raw.end());
        auto body=slice(bytes,pos+30+nameLength,length);
        check(!body.empty());
        if(name=="profile.json" && !canonical.count && length<=jsonLimit)
            result.json.assign(body.begin(),body.end());
        else {
            check(name=="cover" || name=="banner");
            auto& target=name=="cover"?result.cover:result.banner;
            check(target.empty() && length<=imageLimit);
            target.assign(body.begin(),body.end());
        }
        canonical.add(name,body);
        pos+=30+nameLength+length;
    }
    // Сверяем также каталог, CRC, смещения, флаги и отсутствие хвоста.
    canonical.finish();
    check(!result.json.empty() && canonical.data==bytes);
    if(!result.cover.empty())validate(result.cover);
    if(!result.banner.empty())validate(result.banner);
    return result;
}

void Archive::save(const fs::path& file) const {
    check(!json.empty() && json.size()<=jsonLimit && cover.size()<=imageLimit && banner.size()<=imageLimit);
    ModelZip zip;
    zip.add("profile.json",View(reinterpret_cast<const unsigned char*>(json.data()),json.size()));
    if(!cover.empty())zip.add("cover",cover);
    if(!banner.empty())zip.add("banner",banner);
    zip.finish();
    publish(file,zip.data);
}
}
