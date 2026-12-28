/**
 * Контроль BSP-полос на синтетических панелях. Проверяет форму дуги,
 * отклонение плоскостей, вогнутых стыков и несвязанных рёбер.
 */
#include <climits>
#include "../goldsrc/brush_motion.hpp"
#include <cassert>
using namespace rse::studio::bsp;
/// Три панели с поворотом соседних граней вокруг вертикального ребра.
static std::vector<ArcPatch> sample(float angle,bool connected=true){
    BrushCurves curves;
    float x=std::cos(angle),y=std::sin(angle);
    Point a{-8,0,0},b{0,0,0},up{0,0,4};
    auto panel=[&](Point l,Point r,Point n,unsigned id){
        curves.add({l,r,r+up,l+up},{id+10,id+1,id+20,id},n);
    };
    panel(a,b,{0,1,0},2);
    panel(a-Point{8*x,8*y,0},a,{-y,x,0},1);
    panel(b,b+Point{8*x,-8*y,0},{y,x,0},connected?3:6);
    std::vector<ArcPatch> out;
    curves.finish(out);
    return out;
}
/// При повороте с переносом нормаль только вращается. В следующем кадре
/// без видимых сущностей не должно оставаться геометрии предыдущей позы.
static void verifyMotion(){
    auto arcs=sample(.785398f);
    std::array<unsigned char,4096> entity{};
    int index=40;
    Point origin{100,200,20},angles{0,90,0};
    std::memcpy(entity.data()+728,&index,4);
    std::memcpy(entity.data()+2888,&origin,sizeof(origin));
    std::memcpy(entity.data()+2900,&angles,sizeof(angles));
    MotionFrame frame;
    MovingParts parts{{39,arcs}};
    frame.record(entity.data(),"*38");
    frame.record(entity.data(),"*39");
    frame.resolve(parts);
    assert(frame.visible.size()==1);
    const auto& f=frame.visible.front();
    assert(std::abs(f.a.x-100)<.001f && std::abs(f.a.y-192)<.001f);
    assert(std::abs(f.normal.x+1)<.001f && std::abs(f.normal.y)<.001f);
    frame.resolve(parts);
    assert(frame.visible.empty());
    entity[760]=1;
    frame.record(entity.data(),"*39");
    frame.resolve(parts);
    assert(frame.visible.empty());
}
/// Шток шлюза построен по целочисленной сетке. Разомкнутую полосу
/// с таким же перепадом углов нельзя автоматически считать цилиндром.
static void verifyOctagon(){
    Point end[]={{6,0,0},{4,4,0},{0,6,0},{-4,4,0},{-6,0,0},{-4,-4,0},{0,-6,0},{4,-4,0}};
    Point axis{0,0,160};
    BrushCurves curves;
    std::vector<ArcPatch> arcs;
    for(unsigned i=0;i<8;++i){
        unsigned j=(i+1)%8;
        auto a=end[i],b=end[j],n=cross(b-a,axis);
        unsigned short ids[]={static_cast<unsigned short>(i),static_cast<unsigned short>(j),
            static_cast<unsigned short>(20+i),static_cast<unsigned short>(8+j),static_cast<unsigned short>(8+i)};
        curves.addFace({a,b,b+axis*.5f,b+axis,a+axis},ids,n*(1.f/std::sqrt(dot(n,n))));
        if(i==6){
            curves.finish(arcs);
            assert(arcs.empty());
        }
    }
    curves.finish(arcs);
    assert(arcs.size()==8);
    for(const auto& f:arcs){
        assert(std::abs(f.left+f.right-1.4f)<.001f);
        assert(std::abs(std::abs(f.left-f.right)-.2f)<.001f);
    }
}
/// Сторона одной панели примыкает к двум коротким секциям.
/// Сглаживание разрешается только после покрытия всей стороны.
static void verifyJunction(){
    BrushCurves curves;
    Point up{0,0,20},a{-8,0,0},b{},l{-14,-6,0},r{6,-6,0};
    unsigned short center[]{0,1,2,3,4},left[]{5,0,4,6},bottom[]{1,7,8,2},top[]{2,8,9,3};
    curves.addFace({a,b,b+up*.5f,b+up,a+up},center,{0,1,0});
    curves.addFace({l,a,a+up,l+up},left,{-.707107f,.707107f,0});
    curves.addFace({b,r,r+up*.5f,b+up*.5f},bottom,{.707107f,.707107f,0});
    std::vector<ArcPatch> result;
    curves.finish(result);
    assert(result.empty());
    curves.addFace({b+up*.5f,r+up*.5f,r+up,b+up},top,{.707107f,.707107f,0});
    curves.finish(result);
    assert(result.size()==1);
}
/// Передняя рамка и задняя крышка имеют разный уклон. Ни крышка,
/// ни продольные кромки её рамки не должны превращаться в дуги.
static void verifyBezel(float radius,float depth){
    BrushCurves curves;
    Point front[]={{-radius,-radius,0},{radius,-radius,0},{radius,radius,0},{-radius,radius,0}};
    curves.add({front[0],front[1],front[2],front[3]},{0,1,2,3},{0,0,1});
    for(unsigned i=0;i<4;++i){
        unsigned j=(i+1)%4;
        Point a=front[i],b=front[j];
        Point c=b*(8.f/radius)-Point{0,0,depth},d=a*(8.f/radius)-Point{0,0,depth};
        auto n=cross(c-b,b-a);
        curves.add({a,b,c,d},{i,4+j,8+i,4+i},n*(1.f/std::sqrt(dot(n,n))));
    }
    std::vector<ArcPatch> patches;
    curves.finish(patches);
    assert(patches.empty());
}
int main(){
    verifyBezel(7,1);
    verifyBezel(6,4);
    verifyJunction();
    verifyOctagon();
    verifyMotion();
    assert(sample(0).empty());
    assert(sample(1.5707963f).empty());
    assert(sample(-.785398f).empty());
    assert(sample(.785398f,false).empty());
    auto arcs=sample(.785398f);
    assert(arcs.size()==1 && std::abs(arcs[0].rise-8*.099456f)<.0001f);
}
