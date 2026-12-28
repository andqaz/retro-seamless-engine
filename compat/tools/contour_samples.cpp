/**
 * Выгружает признаки рёбер исходных MDL из каталогов Classic и HD.
 * Пишет только сводные признаки и идентификаторы областей в stdout.
 */
#define RSE_CONTOUR_DATASET
#include "../goldsrc/contour.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
namespace {
void sample(const rse::contour::Features& features,std::string_view bone){
    std::cout<<bone<<'|';
    for(float x:features)std::cout<<x<<' ';
    std::cout<<'\n';
}
}
#include "../goldsrc/arc_mesh.hpp"
int main(int argc,char** argv){
    for(int i=1;i<argc;++i)for(auto& f:std::filesystem::directory_iterator(argv[i])){
        if(f.path().extension()!=".mdl")continue;
        std::ifstream in(f.path(),std::ios::binary);
        if(!in)return 1;
        std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(in),{});
        if(bytes.size()<244 || std::memcmp(bytes.data(),"IDST",4))continue;
        std::cout<<"@"<<i<<"|"<<f.path().stem().string()<<'\n';
        rse::arc::MeshCopy mesh;
        mesh.build(bytes.data(),unsigned(bytes.size()),1.f);
    }
}
