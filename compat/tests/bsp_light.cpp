/**
 * Проверяет освещение локальных BSP без установки файлов в игру.
 * Контролирует формат и неизменность секций вне карт света.
 */
#include "../bsp/convert.hpp"
#include <fstream>
#include <iostream>
#include <chrono>

/// Принимает пути к файлам BSP. Завершает проверку при повреждённых данных.
int main(int argc,char** argv)try{
    using namespace rse::bsp;
    for(int i=1;i<argc;++i){
        std::ifstream file(argv[i],std::ios::binary);
        Bytes data(std::istreambuf_iterator<char>(file),{});
        World scene(data);
        auto start=std::chrono::steady_clock::now();
        auto output=convert(data);
        check(!output.empty());
        size_t offset=scene.version==29?8:scene.lightOffset;
        check(output.size()==(scene.version==29?8+3*scene.samples:data.size()));
        size_t changed=0;
        for(size_t j=0;j<output.size();++j){
            if(j>=offset && j<offset+3*scene.samples){
                auto src=data[scene.lightOffset+(j-offset)/(scene.version==29?3:1)];
                changed+=src!=output[j];
            }else if(scene.version!=29)check(data[j]==output[j]);
        }
        check(changed>0);
        std::cout<<argv[i]<<" lamps "<<sources(scene).size()<<" patches "<<scene.patches.size()
                 <<" changed "<<100.*changed/(3*scene.samples)<<"% time "
                 <<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<std::endl;
        std::ofstream out(std::string(argv[i])+".out",std::ios::binary);
        out.write(reinterpret_cast<const char*>(output.data()),output.size());
        check(out.good());
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what();return 1;}
