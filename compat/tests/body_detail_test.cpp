/**
 * Автономные проверки детализации без игровых файлов.
 * Проверяют отказ при неполном скелете, бюджет и защиту разных костей
 * на синтетических данных в координатах адаптера Studio.
 */
#include "../skin/body_detail.hpp"
#include <cassert>

using namespace rse::skin;
int main(){
    Profile profile{Kind::Human,1,0,100};
    Surface body;
    for(unsigned i=0;i<64;++i){
        body.points.push_back({i&1?5.f:-5.f,i&2?6.f:-6.f,i&4?99.f:87.f});
        body.weights.push_back(0);
    }
    assert(!uprightBody(body,profile));
    for(int side:{-1,1})for(int j=0;j<10;++j){
        body.points.push_back({6.f*side,0,float(j)});
        body.weights.push_back(side<0?1:2);
    }
    assert(uprightBody(body,profile));
    for(auto& point:body.points)point.x+=500;
    assert(uprightBody(body,profile));
    const StudioTransform identity{{1,0,0},{0,1,0},{0,0,1},{}};
    StudioPose pose(3,identity);
    Surface patch{{{0,0,90},{1,0,90},{0,1,90}},{0,0,0},{{0,1,2}}};
    std::vector<Vec> delta;
    assert(detailBody(patch,pose,profile,0,delta).edges.empty());
    auto base=patch.points;
    patch.points[0].x+=2;
    trimDetail(patch,base,pose,profile);
    assert(patch.points[0].x>0 && patch.points[0].x<=.23f);
    patch.weights={0,1,2};
    patch.points[0].x=2;
    trimDetail(patch,base,pose,profile);
    assert(patch.points[0].x==2);
}
