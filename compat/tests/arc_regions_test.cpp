/**
 * Проверка классификации Biped и ограничений формы обуви и ткани.
 * Используется вместе с тестами стыков Studio перед сборкой клиента.
 */
#include <climits>
#include "../goldsrc/arc_regions.hpp"
#include <cassert>
using namespace rse::arc;
int main(){
    assert(region("Bip01 R Calf")==Region::trousers);
    assert(region("Bip02 L Leg1")==Region::trousers);
    assert(region("Bip01 L Arm1")==Region::upperSleeve);
    assert(region("Bip01 R UpperArm")==Region::upperSleeve);
    auto sleeve=[](float x){
        return contour(Region::upperSleeve,{x,2,0},{x,1,2},{0,1,0},{0,.5f,.8f});
    };
    assert(dot(sleeve(2),sleeve(2))==0);
    assert(sleeve(5).y>0 && sleeve(5).y<sleeve(8).y);
    assert(region("Bip01 L Toe0")==Region::toe);
    assert(region("Bip01 L Finger0")==Region::generic);
    BipedCheck rig;
    rig.observe("Bip01 R Foot",5);
    rig.observe("Bip01 L Foot",6);
    rig.observe("Bip01 R Hand",10);
    rig.observe("Bip01 L Hand",10);
    assert(!rig.humanoid());
    rig.observe("Bip01 R Foot",16);
    rig.observe("Bip01 L Foot",16);
    assert(rig.humanoid());
    auto sole=contour(Region::shoe,{3,4,-1},{3,4,1},{1,0,0},{1,0,0});
    assert(dot(sole,sole)==0);
    auto toe=contour(Region::toe,{0,0,-1},{0,0,1},{.7f,0,-.7f},{.7f,0,.7f});
    assert(toe.x>0 && toe.y==0 && toe.z==0);
    auto leg=contour(Region::trousers,{1,2,0},{8,2,0},{0,1,0},{0,1,0});
    assert(leg.y>0 && leg.y<.25f && leg.x==0);
}
