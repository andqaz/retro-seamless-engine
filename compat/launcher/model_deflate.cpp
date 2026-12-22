/**
 * Декодер сырых блоков DEFLATE для выбранных моделей PK3.
 * Не пишет файлы, не принимает внешних словарей, проверяет смещения и объём.
 */
#include "model_data.hpp"
#include <algorithm>

namespace rse::mesh {
namespace {
struct Bits {
    View bytes;
    size_t cursor{};
    unsigned take(unsigned n) {
        check(cursor+n<=bytes.size()*8);
        unsigned value=0;
        for(unsigned i=0;i<n;++i,++cursor)
            value|=((bytes[cursor/8]>>(cursor%8))&1u)<<i;
        return value;
    }
};
struct Tree {
    unsigned counts[16]{};
    std::vector<unsigned> symbols;
    explicit Tree(std::span<const unsigned> lengths) {
        for(auto bits:lengths) {
            check(bits<=15);
            if(bits) ++counts[bits];
        }
        unsigned space=1;
        for(unsigned i=1;i<=15;++i) {
            check(counts[i]<=space*2);
            space=space*2-counts[i];
            for(unsigned j=0;j<lengths.size();++j)
                if(lengths[j]==i) symbols.push_back(j);
        }
    }
    unsigned decode(Bits& bits) const {
        unsigned code=0,first=0,offset=0;
        for(unsigned i=1;i<=15;++i) {
            code=code*2+bits.take(1);
            if(code>=first && code-first<counts[i]) return symbols[offset+code-first];
            first=(first+counts[i])*2;
            offset+=counts[i];
        }
        throw std::invalid_argument("Invalid prefix code");
    }
};
std::pair<Tree,Tree> tables(Bits& bits,bool fixed) {
    if(fixed) {
        std::vector<unsigned> a(288),b(32,5);
        for(unsigned i=0;i<288;++i) a[i]=i<144?8:i<256?9:i<280?7:8;
        return {Tree(a),Tree(b)};
    }
    const unsigned n=bits.take(5)+257,m=bits.take(5)+1,k=bits.take(4)+4;
    check(n<=286);
    constexpr unsigned order[]={16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    unsigned alphabet[19]{};
    for(unsigned i=0;i<k;++i) alphabet[order[i]]=bits.take(3);
    Tree codes(alphabet);
    std::vector<unsigned> lengths;
    while(lengths.size()<n+m) {
        unsigned c=codes.decode(bits);
        if(c<16) lengths.push_back(c);
        else {
            check(c!=16 || !lengths.empty());
            unsigned count=c==16?bits.take(2)+3:c==17?bits.take(3)+3:bits.take(7)+11;
            check(count<=n+m-lengths.size());
            unsigned value=c==16?lengths.back():0;
            lengths.insert(lengths.end(),count,value);
        }
    }
    check(lengths[256]!=0);
    return {Tree(std::span(lengths).first(n)),Tree(std::span(lengths).subspan(n))};
}
}

Bytes inflate(View data,size_t size) {
    check(size<=16u<<20 && data.size()<=20u<<20);
    Bits bits{data};
    Bytes out;
    out.reserve(size);
    bool last=false;
    unsigned blocks=0;
    while(!last) {
        check(++blocks<=8192);
        last=bits.take(1)!=0;
        auto type=bits.take(2);
        check(type!=3);
        if(!type) {
            bits.cursor=(bits.cursor+7)&~size_t(7);
            auto n=bits.take(16);
            check((bits.take(16)^n)==65535 && n<=size-out.size());
            extend(out,slice(data,bits.cursor/8,n));
            bits.cursor+=8*n;
            continue;
        }
        auto [literals,distances]=tables(bits,type==1);
        for(;;) {
            unsigned token=literals.decode(bits);
            if(token==256) break;
            check(out.size()<size);
            if(token<256) {out.push_back(static_cast<unsigned char>(token)); continue;}
            check(token<=285);
            constexpr unsigned base[]={3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
            unsigned index=token-257;
            unsigned length=base[index]+bits.take(index<8 || index==28?0:index/4-1);
            unsigned code=distances.decode(bits);
            check(code<30);
            unsigned extra=code<4?0:code/2-1;
            unsigned back=code<4?code+1:1+((2+(code&1))<<extra)+bits.take(extra);
            check(back<=out.size() && length<=size-out.size());
            for(unsigned i=0;i<length;++i) out.push_back(out[out.size()-back]);
        }
    }
    check(out.size()==size && (bits.cursor+7)/8==data.size());
    return out;
}
}
