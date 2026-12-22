/**
 * Нативный вывод малой сети и коррекция мягких поверхностей.
 * Признаки повторяют train_objects.py. Геометрия передаётся в общей позе.
 */
#include "object_profile.hpp"
#include "surface_fairing.hpp"
#include <array>
namespace rse::skin {
namespace {
#include "object_weights.inc"
}
Profile classifySurface(const Surface& surface,unsigned bones){
    if(!bones || bones>256 || surface.points.empty() || surface.faces.empty() ||
        surface.weights.size()!=surface.points.size())return {};
    const float n=float(surface.points.size());
    std::vector<unsigned> histogram(bones);
    Vec lo=surface.points.front(),hi=lo;
    double sum=0,square=0;
    for(size_t i=0;i<surface.points.size();++i){
        if(surface.weights[i]>=bones)return {};
        ++histogram[size_t(surface.weights[i])];
        auto p=surface.points[i];
        lo={std::min(p.x,lo.x),std::min(p.y,lo.y),std::min(p.z,lo.z)};
        hi={std::max(p.x,hi.x),std::max(p.y,hi.y),std::max(p.z,hi.z)};
        sum+=p.z;square+=double(p.z)*p.z;
    }
    unsigned same=0;
    for(auto f:surface.faces){
        const auto& w=surface.weights;
        same+=unsigned(w.at(f[0])==w.at(f[1]) && w.at(f[0])==w.at(f[2]));
    }
    auto d=hi-lo;
    float span=std::max({d.x,d.y,d.z});
    if(!(span>1e-5f))return {};
    const float features[]={std::log2(n)/10,std::log2(float(bones))/6,float(surface.faces.size())/(2*n),
        std::min(d.x,d.y)/span,std::max(d.x,d.y)/span,d.z/span,float(same)/float(surface.faces.size()),
        float(*std::max_element(histogram.begin(),histogram.end()))/n,
        float(std::sqrt(std::max(0.,square/n-(sum/n)*(sum/n))))/span};
    static_assert(std::size(features)==std::size(center));
    std::array<float,16> activation{};
    for(unsigned i=0;i<activation.size();++i){
        float v=offset[i];
        for(unsigned j=0;j<std::size(features);++j)v+=hidden[i*9+j]*(features[j]-center[j])/spread[j];
        activation[i]=std::tanh(v);
    }
    std::array<float,4> logits{};
    for(unsigned k=0;k<logits.size();++k){
        logits[k]=bias[k];
        for(unsigned j=0;j<activation.size();++j)logits[k]+=scores[k*16+j]*activation[j];
    }
    auto best=std::max_element(logits.begin(),logits.end());
    float total=0;
    for(float v:logits)total+=std::exp(v-*best);
    float confidence=1.f/total;
    return {confidence>=.60f?Kind(best-logits.begin()):Kind::Unknown,confidence,lo.z,d.z};
}

void shapeOrganic(Surface& bind,const Profile& profile){
    if(profile.kind!=Kind::Human && profile.kind!=Kind::Animal)return;
    // У людей сохраняем рельеф лица и кистей. На округлых оболочках
    // животных сильнее сглаживаем корпус и защищаем конечности.
    const auto input=bind.points;
    fairSurface(bind);
    for(size_t i=0;i<input.size();++i){
        float z=(input[i].z-profile.bottom)/std::max(1e-5f,profile.height);
        float weight=profile.kind==Kind::Animal?
            .78f*std::clamp(z*3.f,0.f,1.f):.42f*std::clamp((.94f-z)*6.f,0.f,1.f);
        bind.points[i]=input[i]+(bind.points[i]-input[i])*weight;
    }
}
}
