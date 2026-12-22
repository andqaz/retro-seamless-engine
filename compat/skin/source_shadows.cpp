/**
 * Выбор направления штатных проекционных теней Source по освещению BSP.
 * Конвертер публикует результат отдельным слоем только для уровней без
 * собственного контроллера. Камера и положение игрока в расчёте не участвуют.
 */
#include "catalog.hpp"
#include <fstream>
#include <numbers>

namespace rse::skin {
namespace {
constexpr unsigned worldLightSize=88;
Bytes stream(std::ifstream& input,View header,uint64_t fileSize,unsigned id) {
    auto at=8+16*id;
    auto offset=read<unsigned>(header,at),size=read<unsigned>(header,at+4);
    if(offset<1036 || !size || size>(2u<<20) || offset+uint64_t(size)>fileSize ||
       read<unsigned>(header,at+8) || read<unsigned>(header,at+12))return {};
    Bytes bytes(size);
    check(bool(input.seekg(offset).read(reinterpret_cast<char*>(bytes.data()),size)));
    return bytes;
}

// У движка один контроллер на уровень. Солнце приоритетнее ламп, а
// переключаемые источники нельзя считать постоянным ориентиром.
Vec dominant(View lights) {
    if(lights.size()%worldLightSize)return {};
    Vec sum{};
    for(size_t i=0;i<lights.size();i+=worldLightSize) {
        auto type=read<unsigned>(lights,i+40);
        if((type!=0 && type!=2 && type!=3) || read<unsigned>(lights,i+44))continue;
        Vec normal=read<Vec>(lights,i+24);
        if(!(length(normal)>.95f && length(normal)<1.05f && normal.z<-.25f))continue;
        if(type==3)return unit(normal);
        float energy=length(read<Vec>(lights,i+12));
        if(energy>0 && std::isfinite(energy))sum=sum+normal*std::sqrt(energy);
    }
    return unit(sum);
}
}

Bytes shadowEntities(std::ifstream& input,View header,uint64_t fileSize) {
    auto dir=dominant(stream(input,header,fileSize,15));
    if(!dir.z)dir=dominant(stream(input,header,fileSize,54));
    if(!dir.z)return {};
    auto bytes=stream(input,header,fileSize,0);
    if(bytes.empty() || bytes.back()!=0 || std::count(bytes.begin(),bytes.end(),0)!=1)return {};
    std::string text(bytes.begin(),bytes.end()-1);
    for(auto& c:text)if(c>='A' && c<='Z')c=char(c-'A'+'a');
    if(!text.starts_with('{') || text.find("\"worldspawn\"")==text.npos ||
       text.find("shadow_control")!=text.npos || text[text.find_last_not_of(" \r\n\t")]!='}')return {};
    constexpr float degrees=180.f/std::numbers::pi_v<float>;
    auto xy=std::hypot(dir.x,dir.y);
    // Почти вертикальные лампы не задают устойчивый азимут.
    auto yaw=xy<.08f?45L:std::lround(std::atan2(dir.y,dir.x)*degrees);
    auto pitch=std::clamp(std::lround(std::atan2(-dir.z,xy)*degrees),35L,69L);
    auto controller="\n{\n\"classname\" \"shadow_control\"\n\"angles\" \""+
        std::to_string(pitch)+" "+std::to_string(yaw)+" 0\"\n"
        "\"color\" \"151 153 158\"\n\"distance\" \"104\"\n}\n";
    bytes.insert(bytes.end()-1,controller.begin(),controller.end());
    return bytes;
}
}
