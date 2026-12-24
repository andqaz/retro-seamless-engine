/**
 * Контрольный вывод реконструкции 4× из RGBA-уровня для галереи.
 * Читает ширину, высоту и пиксели из stdin, пишет увеличенный RGBA-уровень в stdout.
 * Использует тот же декодер, что фоновый поток Direct3D 8.
 */
#include "../enhance/texture_scale4.hpp"
#include <cstdio>
#include <cstring>
#include <io.h>
#include <fcntl.h>

/// Возвращает ненулевой статус при неверном размере или ошибке потока.
int main(int argc,char** argv){
    const bool classic=argc==2 && std::strcmp(argv[1],"--classic")==0;
    if(argc!=1 && !classic)return 4;
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
    unsigned w{},h{};
    if(fread(&w,4,1,stdin)!=1 || fread(&h,4,1,stdin)!=1 ||
       w<8 || h<8 || w>512 || h>512)return 1;
    std::vector<unsigned> pixels(w*h);
    if(fread(pixels.data(),4,pixels.size(),stdin)!=pixels.size())return 2;
    auto out=rse::scale4::expand(pixels,w,h,false,false,!classic);
    if(out.size()!=pixels.size()*16 || fwrite(out.data(),4,out.size(),stdout)!=out.size())return 3;
    return fflush(stdout)!=0;
}
