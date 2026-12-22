/**
 * Проверяет контракт подписи RSE на настоящем файле релиза.
 * Запускается из корня проекта после сборки и подписи установщика.
 */
#include "../launcher/updates.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
std::string readFile(const std::string& path) {
    std::ifstream file("output/windows/"+path,std::ios::binary);
    assert(file);
    return {std::istreambuf_iterator<char>(file),{}};
}
}

int main() {
    using namespace rse::updates;
    assert(newer("1.10.0","1.9.99"));
    assert(!newer("1.0.1","1.0.1"));
    assert(!newer("1.0.1","2.0.0"));
    auto text=readFile("RSE-update.txt");
    auto release=parse(text);
    assert(release.version==current);
    auto setup=readFile("RSE-"+release.version+"-Setup-x64.exe");
    assert(setup.size()==release.size && sha256(setup)==release.digest);
    setup.back()^=1;
    assert(sha256(setup)!=release.digest);
    for(auto pos:{size_t(5),text.size()-1}) {
        auto changed=text;
        changed[pos]=changed[pos]=='0'?'1':'0';
        try { parse(changed); return 1; }
        catch(const std::runtime_error&) { continue; }
    }
    std::cout<<"PASS version, signature, payload and tampering checks\n";
}
