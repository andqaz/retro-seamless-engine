/**
 * Проверка весов мягкой тени и сброса состояния между картами.
 * Принимает локальные BSP тестового стенда, не меняет игровые файлы.
 */
#include "../bsp/pose.h"
#include <fstream>
#include <vector>
#include <cmath>
#include <cstdlib>
#include <iostream>
/// Проверяет видимость источника, направление и суммарную непрозрачность диска.
int main(int argc,char** argv){
    if(argc!=4)return 1;
    _putenv_s("RSE_POSE","1");
    _putenv_s("RSE_HARD_SHADOW","");
    for(int i=1;i<argc;i++){
        std::ifstream stream(argv[i],std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(stream)),{});
        if(data.empty())return 2;
        RseMap(data.data(),int(data.size()));
        for(int j=0;j<256;j++)RseStyle(j,0);
        const RseRay* rays=nullptr;
        int checked=0;
        for(int x=-1024;x<1024 && !checked;x+=64)for(int y=-1024;y<1024 && !checked;y+=64)
        for(int z=-256;z<512 && !checked;z+=64){
            float c[]={float(x),float(y),float(z)},p[]={float(x+12),float(y),float(z+32)},rgb[]={1,1,1};
            RseBegin(c,20);
            RseDynamic(p,256,rgb);
            int count=RseRays(&rays);
            if(!count)continue;
            if(count!=17)return 3;
            float lamp[]={1.f,.5f,.1f},gain[3],dir[3];
            RseIrradiance(c);
            if(RseResolve(gain,dir))return 7;
            RseFlash(p,256,lamp);
            if(!RseResolve(gain,dir) || gain[0]<=gain[1] || gain[1]<=gain[2] || dir[2]<=0)return 8;
            float front[]={0,0,1},right[]={1,0,0},up[]={0,1,0},fov[2];
            RseOrb volumes[4];
            RseView(c,front,right,up,90,60);
            RseEmitter(p,160,lamp);
            if(RseVolumes(volumes,fov)!=1 || volumes[0].strength<=0 ||
               std::abs(fov[0]-1)>.001f || volumes[0].b>=volumes[0].r)return 9;
            if(RseVolumes(volumes,fov))return 10;
            float opacity=1,avg=0;
            for(int k=0;k<count;k++){opacity*=1-rays[k].alpha;avg+=rays[k].x;}
            if(opacity<.37f || opacity>.45f || std::abs(avg/count-12.f/41)>.0001f)return 4;
            checked++;
        }
        if(!checked)return 5;
        RseMap(nullptr,0);
        if(RseRays(&rays)!=0)return 6;
        std::cout<<argv[i]<<" ok"<<std::endl;
    }
}