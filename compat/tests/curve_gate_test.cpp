/** Регрессии выбора кромок при загрузке карт и моделей GoldSrc. */
#include "../goldsrc/curve_gate.hpp"
#include <cassert>
int main(){
    using namespace rse::curve;
    assert(studio(.32f,.32f,.7952f,true));
    assert(!studio(.32f,.32f,.43f,false));
    assert(!studio(0,0,1,true));
    assert(panel(.7f,.7f,0,false));
    assert(!panel(.91f,.48f,0,false));
    assert(!panel(1,1,0,true));
    for(int i=1;i<75;++i){
        float x=i*.01f;
        assert(studio(x,.22f,.81f,true)==studio(.22f,x,.81f,true));
    }
}
