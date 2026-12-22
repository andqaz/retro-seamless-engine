/**
 * Потоковое чтение замеров RSE. Незавершённую последнюю строку откладывает
 * до следующего обновления. Паузы загрузки учитываются в итоговых показателях.
 */
#include "analysis.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <numeric>
#include <string>

Stats analyze(const std::filesystem::path &csv,unsigned limit) {
    Stats stats;
    std::ifstream input(csv,std::ios::binary);
    if(!input) return stats;
    // Короткий диапазон читается с конца даже после многочасовой игры.
    if(limit) {
        input.seekg(0,std::ios::end);
        auto length=std::streamoff(input.tellg());
        input.seekg(std::max<std::streamoff>(0,length-std::streamoff(limit)*48));
    }
    std::string line;
    std::getline(input,line);
    auto &v=stats.samples;
    while(std::getline(input,line) && !input.eof()) {
        if(!line.empty() && line.back()=='\r') line.pop_back();
        auto comma=line.find(',');
        if(comma==std::string::npos) continue;
        double ms{};
        auto end=line.data()+line.size();
        auto r=std::from_chars(line.data()+comma+1,end,ms);
        if(r.ec==std::errc{} && r.ptr==end && std::isfinite(ms) && ms>0) v.push_back(ms);
    }
    if(v.empty()) return stats;
    if(limit && v.size()>limit) v.erase(v.begin(),v.end()-limit);
    auto sorted=v;
    std::sort(sorted.begin(),sorted.end());
    const auto n=sorted.size();
    const auto tail=(n+99)/100;
    stats.seconds=std::accumulate(v.begin(),v.end(),0.)/1000;
    stats.fps=n/stats.seconds;
    stats.median=(sorted[(n-1)/2]+sorted[n/2])/2;
    stats.p95=sorted[(n*95+99)/100-1];
    stats.worst=sorted.back();
    stats.low=1000.*tail/std::accumulate(sorted.end()-tail,sorted.end(),0.);
    stats.stalls=unsigned(sorted.end()-std::upper_bound(sorted.begin(),sorted.end(),50.0));
    return stats;
}
