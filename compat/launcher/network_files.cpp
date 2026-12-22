/**
 * Настройки LAN игр без аргументов выбора сетевого интерфейса.
 * При возврате к штатному выбору восстанавливаются только сетевые поля.
 * Остальные параметры, записанные игрой за время сеанса, сохраняются.
 */
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <winrt/base.h>
#include <fstream>
#include <sstream>
#include "network.hpp"

namespace rse::net {
namespace fs=std::filesystem;
using namespace winrt;
namespace {
std::string read(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    if(!in || fs::file_size(path)>1024*1024) throw hresult_error(E_FAIL,L"Cannot read game network settings.");
    std::string text{std::istreambuf_iterator<char>(in),{}};
    if(in.bad() || text.find('\0')!=std::string::npos)
        throw hresult_error(E_FAIL,L"Unsupported network settings format.");
    return text;
}
void write(const fs::path& file,const std::string& text) {
    const auto tmp=file.wstring()+L".rse-network.tmp";
    auto handle=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle==INVALID_HANDLE_VALUE) throw_last_error();
    DWORD count{};
    const bool ok=WriteFile(handle,text.data(),DWORD(text.size()),&count,nullptr) && count==text.size();
    CloseHandle(handle);
    if(!ok || !MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        throw hresult_error(E_FAIL,L"Could not save game network settings. Close any running game.");
    }
}
bool matches(const std::string& line,const std::string& key,char separator) {
    auto first=line.find_first_not_of(" \t");
    if(first==std::string::npos || _strnicmp(line.c_str()+first,key.c_str(),key.size())) return false;
    auto pos=line.find_first_not_of(" \t",first+key.size());
    return pos!=std::string::npos && line[pos]==separator;
}
std::string replaceField(const std::string& current,const std::string& original,
                         const std::string& key,char separator,const std::string& ip) {
    std::string value;
    if(!ip.empty()) value=key+(separator=='='?" = ":": ")+ip;
    else {
        std::istringstream lines(original.starts_with("\xef\xbb\xbf")?original.substr(3):original);
        for(std::string line;std::getline(lines,line);) if(matches(line,key,separator)) {
            if(!line.empty() && line.back()=='\r') line.pop_back();
            if(!value.empty()) value+="\r\n";
            value+=line;
        }
    }
    const std::string eol=current.find('\n')!=std::string::npos && current.find("\r\n")==std::string::npos?"\n":"\r\n";
    const bool bom=current.starts_with("\xef\xbb\xbf");
    std::string result=current.substr(0,bom?3:0);
    bool found=false;
    for(size_t i=result.size();i<current.size();) {
        auto end=current.find('\n',i);
        end=end==std::string::npos?current.size():end+1;
        auto line=current.substr(i,end-i);
        if(!matches(line,key,separator)) result+=line;
        else {
            if(!found && !value.empty()) result+=value+eol;
            found=true;
        }
        i=end;
    }
    if(!found && !value.empty()) {
        if(!result.empty() && result.back()!='\n') result+=eol;
        result+=value+eol;
    }
    return result;
}
}

void updateFile(const fs::path& file,bool generals,const std::wstring& address) {
    const fs::path backup=file.wstring()+L".rse-network.bak";
    if(address.empty() && !fs::exists(backup)) return;
    if(generals && !fs::exists(file))
        throw hresult_error(E_FAIL,L"Run Generals once with Game default to create Options.ini.");
    auto text=fs::exists(file)?read(file):std::string{};
    if(!fs::exists(backup)) write(backup,text);
    const auto original=read(backup);
    const auto ip=to_string(address);
    if(generals) {
        text=replaceField(text,original,"IPAddress",'=',ip);
        text=replaceField(text,original,"GameSpyIPAddress",'=',ip);
    } else text=replaceField(text,original,"NIC",':',ip);
    if(address.empty() && !generals && text.empty() && original.empty()) fs::remove(file);
    else write(file,text);
    if(address.empty()) fs::remove(backup);
}

void configure(const std::wstring& game,const fs::path& dir,const std::wstring& address) {
    if(game==L"generals" || game==L"zero") {
        wchar_t documents[MAX_PATH]{};
        check_hresult(SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,documents));
        updateFile(fs::path(documents)/(game==L"zero"?L"Command and Conquer Generals Zero Hour Data/Options.ini":L"Command and Conquer Generals Data/Options.ini"),true,address);
    } else if(game==L"emperor") {
        wchar_t host[MAX_COMPUTERNAME_LENGTH+1]{};
        DWORD count=DWORD(std::size(host));
        check_bool(GetComputerNameW(host,&count));
        updateFile(dir/(std::wstring(L"nics_")+host+L".ini"),false,address);
    }
}
}
