/**
 * Отбор объёмов рассеяния по видимости BSP и угловому размеру.
 * Передаёт в Film только четыре наиболее заметных источника без чтения GPU.
 */
namespace {
RseOrb orbs[4];
int used;
float tangent[2];
Vec camera,front,side,top;
bool viewReady;
Vec vec(const float* v){return {v[0],v[1],v[2]};}
void insertOrb(const Lamp& lamp,float intensity){
    Vec d=lamp.p-camera;
    float z=dot(d,front);
    float radius=lamp.flame?std::clamp(.185f*lamp.radius,25.f,72.f)
        :std::clamp(.14f*lamp.radius,18.f,60.f);
    if(z<12 || z>radius*14)return;
    // Внутри крупной вспышки не окрашиваем весь экран одним цветом.
    float originalRadius=radius;
    radius=std::min(radius,z*.32f);
    intensity*=std::sqrt(radius/originalRadius);
    float x=dot(d,side),y=dot(d,top);
    if(std::abs(x)>z*tangent[0]+radius || std::abs(y)>z*tangent[1]+radius)return;
    float strength=intensity*std::min(1.f,z/radius)/(1+.025f*dot(d,d)/(radius*radius));
    if(strength<.009f || (used==4 && strength<=orbs[3].strength))return;
    if(!scene->visible(camera,lamp.p))return;
    int i=std::min(used,3);
    while(i>0 && strength>orbs[i-1].strength){orbs[i]=orbs[i-1];--i;}
    orbs[i]={x/radius,y/radius,z/radius,strength,lamp.color.x,lamp.color.y,lamp.color.z};
    used=std::min(4,used+1);
}
}
void RseView(const float* eye,const float* forward,const float* right,const float* up,float fx,float fy){
    used=0;viewReady=false;
    if(!scene || !(fx>1 && fx<179 && fy>1 && fy<179))return;
    tangent[0]=std::tan(fx*.00872664626f);
    tangent[1]=std::tan(fy*.00872664626f);
    camera=vec(eye);front=vec(forward);side=vec(right);top=vec(up);
    viewReady=true;
    // Факелы без стиля в BSP всё равно имеют анимированное пламя.
    // Фаза привязана к координатам, частота не зависит от FPS.
    static const auto start=std::chrono::steady_clock::now();
    const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    for(const auto& lamp:lights){
        float intensity=.115f;
        if(lamp.flame){
            intensity=.53f;
            if(!lamp.style){
                const double phase=lamp.p.x*.071+lamp.p.y*.132+lamp.p.z*.052;
                intensity*=float(1.+.095*std::sin(13.*seconds+phase)+.055*std::sin(26.9*seconds-phase));
            }
        }
        insertOrb(lamp,intensity*styles[lamp.style]);
    }
}
void RseEmitter(const float* origin,float radius,const float* rgb){
    if(!scene || !viewReady || !(radius>32))return;
    Vec c=vec(rgb);
    float peak=std::max({c.x,c.y,c.z});
    if(!(peak>.01f) || !valid(c) || !valid(vec(origin)))return;
    c={std::max(0.f,c.x),std::max(0.f,c.y),std::max(0.f,c.z)};
    insertOrb({vec(origin),c*(1/peak),radius*1.45f,0},.28f*std::min(1.f,radius/160));
}
int RseVolumes(RseOrb* out,float* fov){
    std::copy_n(orbs,used,out);
    std::copy_n(tangent,2,fov);
    int n=used;
    // Диагностика только по запросу, без записи на каждом кадре.
    static int reports=0;
    if(n && reports<8 && std::getenv("RSE_POSE_TRACE")){
        if(auto log=std::fopen("rse-pose.log","a")){
            std::fprintf(log,"volumes=%d lamps=%zu strength=%.5f\n",n,lights.size(),out[0].strength);
            std::fclose(log);
            ++reports;
        }
    }
    used=0;viewReady=false;
    return n;
}
