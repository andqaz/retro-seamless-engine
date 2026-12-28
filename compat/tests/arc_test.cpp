/**
 * Регрессия интерполяции Studio. Проверяет запрет изменения плоскости
 * и прямого угла, а также разбиение треугольника на общей дуге.
 */
#include "../goldsrc/arc_rings.hpp"
#include <cassert>
using namespace rse::arc;
/// Проверяет, что одиночный диск остаётся плоским, а два связанных обода сглаживаются.
static void ringTest(){
    std::vector<bspPoint> points;
    EdgeMap edges;
    for(short i=0;i<16;++i){
        float t=float(i%8)*.78539816f;
        points.push_back({std::cos(t),std::sin(t),float(i/8)});
        edges[key(i,short(i%8==7?i-7:i+1))].uses=2;
    }
    auto amount=[&](){auto v=edges.at(key(0,1)).bulge;return dot(v,v);};
    std::vector<unsigned char> bones(16);
    roundRings(points,bones,edges);
    assert(amount()==0);
    for(short i=0;i<8;++i)edges[key(i,short(i+8))].uses=2;
    roundRings(points,bones,edges);
    assert(amount()>.005f && edges.at(key(0,1)).bulge.z==0);
}
/// Совпадающие направления допустимы через границу материалов,
/// но другая кость или жёсткий шов должны сохранять разделение.
static void testNormalSeam(){
    std::vector<bspPoint> normals{{0,0,1},{0,0,1},{0,0,1},{0,0,1}};
    unsigned char owners[4]{};
    auto count=[&](){
        Edge e;
        e.add({0,0,0,0},{1,1,0,0},{0,0,1});
        e.add({1,3,0,0},{0,2,0,0},{.6f,0,.8f},&normals,owners);
        return e.count;
    };
    assert(count()==2);
    owners[2]=1;
    assert(count()!=2);
    owners[2]=0;
    normals[2]={1,0,0};
    assert(count()!=2);
}
int main(){
    testNormalSeam();
    ringTest();
    assert(surfaceRise(0,.65f)==0 && surfaceRise(.7f,-.3f)==0);
    assert(surfaceRise(.32f,.72f)>0 && surfaceRise(.32f,.72f)==surfaceRise(.72f,.32f));
    assert(surfaceRise(.32f,.32f)==rise(.32f,.32f));
    Corner a{0,0,0,0},b{1,1,10,0},c{2,2,0,10};
    Edge flat,corner,arc;
    for(auto e:{&flat,&corner,&arc})e->add(a,b,{0,0,1});
    flat.add(b,a,{0,0,1});
    corner.add(b,a,{1,0,0});
    arc.add(b,a,{.6f,0,.8f});
    assert(flat.planar && corner.count!=2 && arc.count==2);
    assert(rise(0,0)==0 && rise(.2f,-.2f)==0 && rise(.3f,.3f)>.07f);
    arc.midpoint=3;
    std::vector<short> output;
    emit({a,b,c},{{key(0,1),arc}},output);
    assert(output.size()==26 && output[5]==3 && output[7]==5);
}
