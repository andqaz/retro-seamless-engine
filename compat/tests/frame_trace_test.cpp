/**
 * Изолированная проверка записи FrameClock для x86-модулей.
 * Сравнивает время вызовов finish, проверяет номера, границы фокуса
 * и сохранность неполного пакета при закрытии сеанса.
 */
#include "../frame_clock.hpp"
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>
#include <stdexcept>

namespace {
void require(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}

void check(bool trace,unsigned samples) {
    constexpr auto path="rse-frames.csv";
    require(SetEnvironmentVariableA("RSE_TRACE",trace?"1":nullptr)!=0,"environment");
    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    std::vector<double> timings;
    timings.reserve(samples);
    {
        rse::FrameClock clock;
        clock.finish();
        for(unsigned i=0;i<samples;++i) {
            if(i==801) {
                clock.discontinuity();
                clock.finish();
            }
            // Ненулевой интервал даже на машинах с грубым шагом QPC.
            LARGE_INTEGER now{},start{},end{};
            QueryPerformanceCounter(&now);
            do { QueryPerformanceCounter(&start); } while(start.QuadPart==now.QuadPart);
            clock.finish();
            QueryPerformanceCounter(&end);
            timings.push_back((end.QuadPart-start.QuadPart)*1000000./freq.QuadPart);
            if(i%300==299) Sleep(1);
        }
    }
    auto spike=std::max_element(timings.begin(),timings.end())-timings.begin();
    std::printf("Slowest interval %u, ",static_cast<unsigned>(spike+1));
    std::sort(timings.begin(),timings.end());
    std::printf("trace=%d finish us p50=%.2f p95=%.2f p99=%.2f max=%.2f\n",
                trace,timings[samples/2],timings[samples*95/100],timings[samples*99/100],timings.back());
    std::ifstream input(path);
    if(!trace) {require(!input,"unexpected log");return;}
    std::string line;
    require(std::getline(input,line) && line=="frame,ms","header");
    unsigned count=0;
    while(std::getline(input,line)) {
        auto comma=line.find(',');
        require(comma!=std::string::npos && std::stoul(line.substr(0,comma))==++count,"frame sequence");
        require(std::stod(line.substr(comma+1))>0 && line.size()-line.find('.')==5,"interval format");
    }
    require(count==samples,"lost samples");
    std::printf("Verified %u intervals\n",count);
}
}

int main(int argc,char**) try {
    const unsigned samples=argc>1?1000007:12007;
    check(false,12007);
    check(true,samples);
    return 0;
} catch(const std::exception& error) {
    std::fprintf(stderr,"%s\n",error.what());
    return 1;
}
