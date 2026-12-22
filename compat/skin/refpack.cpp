/**
 * Декодирование EA RefPack для CRP. Обратная запись использует блоки
 * литералов, чтобы не менять непонятные модели и не зависеть от DLL игры.
 */
#include "legacy.hpp"
namespace rse::skin {
Bytes unpackCar(View input) {
    check(input.size()>=6 && (input[0]==16 || input[0]==17) && input[1]==251);
    size_t pos=input[0]==16?5:8;
    const size_t size=(input[2]<<16)|(input[3]<<8)|input[4];
    Bytes out;
    out.reserve(size);
    auto byte=[&](){return unsigned(read<uint8_t>(input,pos++));};
    for(;;) {
        auto code=byte();
        size_t literal=code&3,length=0,back=0;
        if(code<128) {
            back=1+((code&96)<<3)+byte();
            length=3+((code>>2)&7);
        } else if(code<192) {
            auto high=byte();
            literal=high>>6;
            back=1+((high&63)<<8)+byte();
            length=4+(code&63);
        } else if(code<224) {
            auto high=byte();
            back=1+((code&16)<<12)+(high<<8)+byte();
            length=5+((code&12)<<6)+byte();
        } else if(code<252)literal=4*((code&31)+1);
        check(out.size()+literal+length<=size);
        extend(out,slice(input,pos,literal));
        pos+=literal;
        check(back<=out.size());
        for(size_t i=0;i<length;++i)out.push_back(out[out.size()-back]);
        if(code>=252)break;
    }
    check(out.size()==size);
    return out;
}
Bytes packCar(View data) {
    const auto n=data.size();
    check(n<=0xffffff);
    Bytes out{16,251,uint8_t(n>>16),uint8_t(n>>8),uint8_t(n)};
    size_t pos=0;
    while(n-pos>=4) {
        auto bytes=std::min<size_t>(112,(n-pos)&~size_t(3));
        out.push_back(uint8_t(223+bytes/4));
        extend(out,slice(data,pos,bytes));
        pos+=bytes;
    }
    out.push_back(uint8_t(252+n-pos));
    extend(out,data.subspan(pos));
    return out;
}
}
