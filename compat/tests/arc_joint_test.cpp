/**
 * Проверка адаптивных швов Studio при повороте двух независимых костей.
 * Контролирует совпадение с серединой при складке и запас до соседних рёбер.
 */
#include <climits>
#include "../goldsrc/arc_joint.hpp"
#include <cassert>
using namespace rse::arc;

int main(){
    Matrix bones[2]={{{{1,0,0,0},{0,1,0,0},{0,0,1,0}}},{{{1,0,0,2},{0,1,0,0},{0,0,1,0}}}};
    JointEdge edge{{0,0,0},{0,0,0},{-.3f,0,1},{.3f,0,1},{{1,1,0},{1,-1,0}},0,1,{0,0},0,0,1};
    bspPoint point,normal;
    assert(edge.evaluate(bones,point,normal)>.1f);
    for(int i=-180;i<=180;i++){
        float t=i*.01745329252f,c=std::cos(t),s=std::sin(t);
        bones[0]=Matrix{{{c,0,s,12},{0,1,0,4},{-s,0,c,-8}}};
        bones[1]=Matrix{{{1,0,0,14},{0,1,0,4},{0,0,1,-8}}};
        float lift=edge.evaluate(bones,point,normal);
        auto p=bones[0].map(point)-bspPoint{13,4,-8};
        assert(std::abs(p.x)<.0001f && std::abs(dot(p,p)-lift*lift)<.0001f);
        assert(lift>=0 && lift<=.16f*std::sqrt(1.f+s*s)+.0001f && std::abs(dot(normal,normal)-1)<.0001f);
    }
    edge.opposite[1]=edge.opposite[0];
    assert(edge.evaluate(bones,point,normal)==0);
    bones[1]=bones[0];
    assert(edge.evaluate(bones,point,normal)==0);
}
