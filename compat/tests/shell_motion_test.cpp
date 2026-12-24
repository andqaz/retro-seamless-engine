/**
 * Проверка реакции дополнительных поверхностей на реальные матрицы Studio.
 * Читает локальную копию, проверяет целостность оригинала и диапазон смещений.
 */
#include "../skin/studio_pose.hpp"
#include "../goldsrc/shell_motion.hpp"
#include <fstream>
#include <iostream>

int main(int argc,char** argv){
    using namespace rse::skin;
    using rse::studio::BoneMatrix;
    if(argc!=2)return 2;
    std::ifstream file(argv[1],std::ios::binary);
    Bytes data(std::istreambuf_iterator<char>(file),{});
    check(data.size()>=244 && read<unsigned>(data,72)==data.size());
    auto original=data;
    auto poses=studioPoses(data);
    unsigned changed=0;
    float maximum=0;
    Bytes shadow;
    for(const auto& pose:poses){
        std::vector<BoneMatrix> bones;
        for(auto& t:pose){
            bones.push_back({{{t.x.x,t.y.x,t.z.x,t.offset.x},
                              {t.x.y,t.y.y,t.z.y,t.offset.y},
                              {t.x.z,t.y.z,t.z.z,t.offset.z}}});
        }
        if(!rse::studio::flexShell(data.data(),bones.data(),shadow))continue;
        ++changed;
        auto at=read<unsigned>(data,68);
        auto count=read<unsigned>(data,at);
        at+=12+16*read<unsigned>(data,at+4);
        for(unsigned i=0;i<count;++i){
            auto base=read<unsigned>(data,at+4),n=read<unsigned>(data,at+12);
            for(unsigned j=0;j<n;++j){
                const auto delta=length(read<Vec>(shadow,base+12*j)-read<Vec>(data,base+12*j));
                check(std::isfinite(delta));
                maximum=std::max(maximum,delta);
            }
            at+=28+12*n;
        }
    }
    std::cout<<changed<<" of "<<poses.size()<<" poses compressed, max "<<maximum<<std::endl;
    check(data==original && changed>0 && changed<poses.size() && maximum>0);
}
