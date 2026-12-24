/**
 * Регрессия контактов кистей и движения челюсти на реальных позах Studio.
 * Сверяет сжатие с описанием DIG1 и при указании пути выгружает
 * мировые координаты для независимой проверки пересечений сеток.
 */
#include "../skin/studio_pose.hpp"
#include "../goldsrc/shell_motion.hpp"
#include <chrono>
#include <source_location>
#include <fstream>
#include <iostream>

namespace {
using namespace rse::skin;
using rse::studio::BoneMatrix;

/// Печатает место нарушения до остановки, чтобы различать геометрию и ошибку кеша.
void validatePose(bool ok,const std::source_location where=std::source_location::current()){
    if(!ok){
        std::cerr<<"Studio pose invariant failed at "<<where.function_name()<<":"<<where.line()<<std::endl;
        std::exit(1);
    }
}

/// Пропускает старые блоки RSEF до первой записи о кисти.
unsigned firstHand(const Bytes& data,unsigned& count){
    auto descriptor=read<unsigned>(data,68);
    auto cursor=descriptor+12+16*read<unsigned>(data,descriptor+4);
    for(unsigned i=0;i<read<unsigned>(data,descriptor);++i)
        cursor+=28+12*read<unsigned>(data,cursor+12);
    validatePose(read<unsigned>(data,cursor)==0x31474944);
    count=read<unsigned>(data,cursor+8);
    validatePose(count>0 && count<=12);
    return cursor+12+16*read<unsigned>(data,cursor+4);
}

/// Поток повторяет порядок вершин первых вариантов всех групп Studio.
void writePose(std::ostream& stream,const Bytes& mesh,const std::vector<BoneMatrix>& bones){
    using rse::studio::Point;
    for(unsigned i=0;i<read<unsigned>(mesh,204);++i){
        auto part=read<unsigned>(mesh,read<unsigned>(mesh,208)+76*i+72);
        auto bind=read<unsigned>(mesh,part+84),vertices=read<unsigned>(mesh,part+88);
        for(unsigned j=0;j<read<unsigned>(mesh,part+80);++j){
            auto bone=read<unsigned char>(mesh,bind+j);
            Point point=bones.at(bone).map(read<Point>(mesh,vertices+12*j));
            stream.write(reinterpret_cast<const char*>(&point),sizeof(point));
        }
    }
    validatePose(stream.good());
}

/// Проверяет единый масштаб пяти пальцев и неизменность опорной точки.
float measure(const Bytes& data,const Bytes& mesh,unsigned at){
    auto start=read<unsigned>(data,at+4);
    validatePose(read<unsigned>(data,at+12)==150);
    auto palm=read<Vec>(data,at+16);
    float scale=1;
    for(unsigned i=0;i<150;++i){
        auto a=read<Vec>(data,start+12*i)-palm,b=read<Vec>(mesh,start+12*i)-palm;
        if(!i)scale=length(b)/length(a);
        validatePose(scale>=.0029f && scale<=1.0001f && length(a*scale-b)<.0001f);
    }
    return scale;
}
}

/// Проверяет три длины на каждом пальце и разброс сгибов в одной позе.
float checkCurl(const Bytes& data,const Bytes& mesh,unsigned descriptor){
    const auto at=read<unsigned>(data,descriptor+4);
    const auto a=rse::studio::fingers::centers(data.data(),at);
    const auto b=rse::studio::fingers::centers(mesh.data(),at);
    float minimum=1,maximum=-1,scale=0;
    for(unsigned d=0;d<5;++d){
        auto original=a[d][0]-a[0][0],next=b[d][0]-b[0][0];
        validatePose(std::abs(dot(original,original)-dot(next,next))<.0003f);
        for(unsigned j=1;j<4;++j){
            auto u=a[d][j]-a[d][j-1],v=b[d][j]-b[d][j-1];
            auto ratio=std::sqrt(dot(v,v)/dot(u,u));
            if(!d && j==1)scale=ratio;
            validatePose(std::abs(ratio-scale)<.0001f && ratio>=.0029f && ratio<=1.0001f);
        }
        auto u=b[d][1]-b[d][0],v=b[d][3]-b[d][2];
        float cosine=dot(u,v)/std::sqrt(dot(u,u)*dot(v,v));
        minimum=std::min(minimum,cosine);
        maximum=std::max(maximum,cosine);
    }
    validatePose(maximum-minimum>.025f);
    return scale;
}

int main(int argc,char** argv){
    const bool baseline=argc==4 && std::strcmp(argv[3],"--base")==0;
    // Полная сетка с двумя привязками вместо прежних колец DIG1.
    const bool surface=argc==4 && std::strcmp(argv[3],"--surface")==0;
    if(argc!=2 && argc!=3 && !baseline && !surface)return 2;
    std::ifstream input(argv[1],std::ios::binary);
    Bytes data(std::istreambuf_iterator<char>(input),{});
    validatePose(data.size()>=244 && read<unsigned>(data,72)==data.size());
    auto poses=studioPoses(data);
    auto original=data;
    unsigned countHands{};
    auto hand=(baseline || surface)?0u:firstHand(data,countHands);
    std::ofstream out;
    if(argc>=3){out.open(argv[2],std::ios::binary);validatePose(out.good());}
    const bool jointed=!baseline && std::memcmp(data.data()+hand+28*countHands,"JNT2",4)==0;
    unsigned changed=0,free=0;
    std::vector<std::vector<BoneMatrix>> inputs;
    Bytes shadow,full;
    rse::studio::PoseCache cache;
    for(const auto& pose:poses){
        std::vector<BoneMatrix> bones;
        for(const auto& t:pose)
            bones.push_back({{{t.x.x,t.y.x,t.z.x,t.offset.x},
                              {t.x.y,t.y.y,t.z.y,t.offset.y},
                              {t.x.z,t.y.z,t.z.z,t.offset.z}}});
        if(baseline){writePose(out,data,bones);continue;}
        inputs.push_back(bones);
        bool active=rse::studio::flexShell(data.data(),bones.data(),shadow,&cache)!=nullptr;
        const auto& mesh=active?shadow:data;
        bool reference=rse::studio::flexShell(data.data(),bones.data(),full)!=nullptr;
        validatePose(active==reference && (!active || shadow==full));
        for(unsigned pos=hand;pos<hand+28*countHands;pos+=28){
            if(jointed){
                if(checkCurl(data,mesh,pos)<.999f)++changed;
                else ++free;
            }
            else if(measure(data,mesh,pos)<.999f)++changed;
            else ++free;
        }
        if(surface)validatePose(active);
        if(argc==3 || surface)writePose(out,mesh,bones);
        if(&pose==&poses.front()){
            // Проверки ошибок не должны перезаписывать буфер живого PoseCache.
            Bytes rejected;
            auto bad=data;
            if(!surface){
                bad[hand+12]=1;
                validatePose(!rse::studio::flexShell(bad.data(),bones.data(),rejected));
            }else{
                const auto palms=read<unsigned>(data,68)+12;
                validatePose(read<unsigned>(data,palms)==0x314c4150);
                const auto part=palms+24+2*rse::studio::fingers::proxyBytes;
                validatePose(part+96<read<unsigned>(data,184));
                // Неверное число кистей, кость, диапазон и NaN в первом весе.
                for(auto offset:{palms+4,palms+8,part,part+8,part+92}){
                    bad=data;
                    std::memset(bad.data()+offset,0xff,4);
                    validatePose(!rse::studio::flexShell(bad.data(),bones.data(),rejected));
                }
            }
#ifdef RSE_VISAGE
            const auto table=read<unsigned>(data,184);
            if(table>=252 && std::memcmp(data.data()+table-8,"JAW1",4)==0){
                const auto length=read<unsigned>(data,table-4);
                validatePose(length>=48 && length<=table-252);
                // Повреждённые длина блока и вес первой вершины (NaN)
                // должны приводить к отказу до передачи копии рендереру.
                const auto firstWeight=table-8-length+8+12;
                for(auto offset:{table-4,firstWeight}){
                    bad=data;
                    std::memset(bad.data()+offset,0xff,4);
                    if(rse::studio::flexShell(bad.data(),bones.data(),rejected)){
                        std::cerr<<"Invalid jaw "<<(offset==firstWeight?"weight":"length")<<" accepted"<<std::endl;
                        return 1;
                    }
                }
            }
#endif
        }
    }
    if(baseline)return out.good()?0:1;
    std::cout<<argv[1]<<" poses "<<poses.size()<<" retracted "<<changed<<" free "<<free<<std::endl;
    validatePose(data==original && (surface || ((jointed ? !changed : changed>0) && free)));
    // Оба варианта используют одни матрицы, без чтения модели и записи дампа.
    auto elapsed=[&](rse::studio::PoseCache* journal,Bytes& target){
        const auto start=std::chrono::steady_clock::now();
        size_t count=0;
        for(const auto& bones:inputs)
            if(rse::studio::flexShell(data.data(),bones.data(),target,journal))++count;
        const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start);
        validatePose(count>0);
        return 1e6*seconds.count()/inputs.size();
    };
    std::array<double,9> cached{},uncached{};
    for(unsigned i=0;i<cached.size();++i){
        if(i%2)uncached[i]=elapsed(nullptr,full);
        cached[i]=elapsed(&cache,shadow);
        if(!(i%2))uncached[i]=elapsed(nullptr,full);
    }
    std::sort(cached.begin(),cached.end());
    std::sort(uncached.begin(),uncached.end());
    std::cout<<"median us/pose (all probes, full copy / cached) "
             <<uncached[4]<<" / "<<cached[4]<<std::endl;
}
