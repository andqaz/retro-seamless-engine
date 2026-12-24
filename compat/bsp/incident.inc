/**
 * Угловое распределение падающего света для нормалей MDL, MD2 и MD3.
 * Суммирует видимые источники карты и текущего кадра в мировых координатах.
 */
struct Incident {
    Vec energy{},moment{};
    float sum=0;
    void sample(Vec pos,Vec lamp,float radius,Vec rgb,float intensity){
        Vec delta=lamp-pos;
        float ds=dot(delta,delta),rr=radius*radius;
        if(!(ds<rr && intensity>0))return;
        float f=1-ds/rr;
        float weight=intensity*f*f/(1+6*ds/rr);
        if(weight<.01f || !scene->visible(pos,lamp))return;
        energy=energy+rgb*weight;
        moment=moment+delta*(weight/std::sqrt(16+ds));
        sum+=weight;
    }
};
static Incident incoming;
static Vec anchor;
void RseIrradiance(const float* origin){
    incoming={};
    anchor={origin[0],origin[1],origin[2]};
    if(!scene || !valid(anchor))return;
    for(auto& l:lights)incoming.sample(anchor,l.p,l.radius,l.color,styles[l.style]);
}
void RseFlash(const float* p,float radius,const float* color){
    if(!scene || !valid(anchor))return;
    Vec c={color[0],color[1],color[2]};
    float peak=std::max({c.x,c.y,c.z});
    if(peak>.001f)incoming.sample(anchor,{p[0],p[1],p[2]},radius,c*(1/peak),1.35f);
}
int RseResolve(float* tint,float* dir){
    if(incoming.sum<.001f)return 0;
    float weight=incoming.sum/(incoming.sum+.25f);
    Vec hue=incoming.energy*(1/incoming.sum);
    float mean=dot(hue,{.30f,.58f,.12f});
    Vec axis=incoming.moment+Vec{.04f,0,.12f};
    axis=axis*(1/std::sqrt(.0001f+dot(axis,axis)));
    float rgb[]={hue.x,hue.y,hue.z};
    for(int i=0;i<3;i++)tint[i]=std::clamp(1+weight*(.14f+.65f*(rgb[i]-mean)),.7f,1.42f);
    dir[0]=axis.x;dir[1]=axis.y;dir[2]=axis.z;
    return 1;
}