/**
 * Проверка подлинности обновлений RSE через Windows CNG. Только подписанный
 * манифест определяет версию, размер и SHA-256 официального установщика.
 */
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <charconv>
#include <sstream>
#include "updates.hpp"
#pragma comment(lib,"bcrypt.lib")

namespace rse::updates {
namespace {
void require(bool valid) {
    if(!valid)throw std::runtime_error("Invalid RSE release");
}

template<size_t N> auto decode(std::string_view text) {
    require(text.size()==N*2);
    std::array<unsigned char,N> bytes{};
    for(auto& byte:bytes) {
        const auto end=text.data()+2;
        auto parsed=std::from_chars(text.data(),end,byte,16);
        require(parsed.ec==std::errc{} && parsed.ptr==end);
        text.remove_prefix(2);
    }
    return bytes;
}

std::array<unsigned,3> parts(std::string_view text) {
    std::array<unsigned,3> numbers{};
    for(size_t i=0;i<numbers.size();++i) {
        const auto end=text.data()+text.size();
        const auto parsed=std::from_chars(text.data(),end,numbers[i]);
        require(parsed.ec==std::errc{});
        if(i==2)require(parsed.ptr==end);
        else {
            require(parsed.ptr!=end && *parsed.ptr=='.');
            text.remove_prefix(parsed.ptr-text.data()+1);
        }
    }
    return numbers;
}
}

bool newer(const std::string& candidate,const std::string& installed) {
    return parts(candidate)>parts(installed);
}

std::string sha256(const std::string& data) {
    unsigned char hash[32]{};
    require(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),ULONG(data.size()),hash,32)==0);
    std::string result;
    constexpr char digits[]="0123456789abcdef";
    for(const auto b:hash) {
        result+=digits[b>>4];
        result+=digits[b&15];
    }
    return result;
}

Release parse(const std::string& manifest) {
    const auto split=manifest.find('\n');
    require(split<192);
    auto payload=manifest.substr(0,split);
    auto signature=decode<64>(manifest.substr(split+1));
    auto hash=decode<32>(sha256(payload));
    auto blob=decode<72>(publicKey);
    BCRYPT_KEY_HANDLE key{};
    require(BCryptImportKeyPair(BCRYPT_ECDSA_P256_ALG_HANDLE,nullptr,BCRYPT_ECCPUBLIC_BLOB,
        &key,blob.data(),ULONG(blob.size()),0)==0);
    const auto status=BCryptVerifySignature(key,nullptr,hash.data(),32,signature.data(),64,0);
    BCryptDestroyKey(key);
    require(status==0);
    Release release;
    std::string prefix,extra;
    std::istringstream input(payload);
    require(bool(input>>prefix>>release.version>>release.size>>release.digest) && !(input>>extra));
    require(prefix=="RSE1" && release.size && release.size<=128*1024*1024);
    parts(release.version);
    decode<32>(release.digest);
    return release;
}
}
