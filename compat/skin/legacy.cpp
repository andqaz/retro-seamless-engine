/**
 * Диспетчер форматов и единая запись позиций. Связывает пакетную подготовку
 * и ручной выбор файла с ядром сглаживания и отчётом RSESkin.
 */
#include "legacy.hpp"
namespace rse::skin {
unsigned adjust(Bytes& out,Surface s,const std::vector<size_t>& positions,Report& log) {
    if(s.faces.empty() || positions.empty())return 0;
    check(positions.size()<=100000 && s.points.empty());
    if(s.weights.empty())s.weights.resize(positions.size());
    for(auto p:positions)s.points.push_back(read<Vec>(out,p));
    auto r=smooth(s,0);
    unsigned count=r.moved;
    if(count) {
        for(size_t i=0;i<positions.size();++i)put(out,positions[i],r.mesh.points[i]);
        auto name=std::to_string(positions.front());
        log.push_back({std::move(s),std::move(r),std::move(name)});
    }
    return count;
}
bool legacyExtension(const fs::path& ext) {
    return ext==".bin" || ext==".dff" || ext==".abc" || ext==".u" || ext==".usx" ||
           ext==".ltb" || ext==".fce" || ext==".crp";
}
Bytes legacy(View data,const fs::path& ext,Report& log) {
    if(ext==".crp" || ext==".fce")return carModel(data,log);
    Bytes out(data.begin(),data.end());
    if(ext==".bin")darkMesh(out,log);
    else if(ext==".ltb")lithBinary(out,log);
    else if(ext==".abc")lithTech(out,log);
    else if(ext==".dff")renderWare(out,log);
    else if(ext==".u" || ext==".usx")unrealPackage(out,log);
    else check(false);
    return out;
}
}
