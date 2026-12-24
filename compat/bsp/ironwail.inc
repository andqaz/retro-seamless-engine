/**
 * Проецирует SSBO-позу Ironwail на поверхности под моделью.
 * Одна маска на свет исключает повторное затемнение треугольниками модели.
 */
extern int RecursiveLightPoint(lightcache_t*,mnode_t*,vec3_t,vec3_t,vec3_t,float*);

// Берём соседние ступени вдоль самой плотной тени, не меняя кэш модели.
static int RseFloors(entity_t *e,const RseRay *rays,int count,mplane_t **planes)
{
    int best=0,n=1;
    for(int i=1;i<count;i++)if(rays[i].alpha>rays[best].alpha)best=i;
    for(int step=1;step<=3;step++){
        float reach=step*16.f;
        vec3_t a={e->origin[0]-reach*rays[best].x,e->origin[1]-reach*rays[best].y,e->origin[2]+24};
        vec3_t b={a[0],a[1],a[2]-112};
        float limit=112;
        lightcache_t cache={0};
        RecursiveLightPoint(&cache,cl.worldmodel->nodes,a,a,b,&limit);
        if(cache.surfidx<=0 || cache.surfidx>cl.worldmodel->numsurfaces)continue;
        mplane_t *candidate=cl.worldmodel->surfaces[cache.surfidx-1].plane;
        if(fabsf(candidate->normal[2])<.6f)continue;
        int i=0;
        while(i<n && planes[i]!=candidate)i++;
        if(i==n)planes[n++]=candidate;
    }
    return n;
}

static void RseAliasPose(entity_t *e, aliasinstance_t pose)
{
    if(e==&cl.viewent || e->lightcache.surfidx<=0 || !cl.worldmodel ||
       e->lightcache.surfidx>cl.worldmodel->numsurfaces || e->model->maxs[2]-e->model->mins[2]<30)return;
    mplane_t *plane=cl.worldmodel->surfaces[e->lightcache.surfidx-1].plane;
    if(fabsf(plane->normal[2])<.6f)return;
    float floorZ=(plane->dist-e->origin[0]*plane->normal[0]-e->origin[1]*plane->normal[1])/plane->normal[2];
    if(floorZ>e->origin[2]+3)return;
    for(int j=0;j<256;j++)RseStyle(j,d_lightstylevalue[j]/256.f);
    RseBegin(e->origin,e->origin[2]-floorZ);
    for(int j=0;j<r_framedata.numlights;j++){
        gpulight_t *l=&r_lightbuffer.lights[j];
        RseDynamic(l->pos,l->radius,l->color);
    }
    const RseRay *rays;
    int count=RseRays(&rays);
    // Ближняя окклюзия сохраняется и вдали от прямых источников.
    static const float contact[][2]={{0,0},{.38f,.1f},{-.38f,-.1f},{-.1f,.38f},{.1f,-.38f}};
    vec3_t distance;
    VectorSubtract(e->origin,r_origin,distance);
    float d2=DotProduct(distance,distance);
    int taps=d2<256*256?5:d2<512*512?1:0;
    if(!count && !taps)return;
    glEnable(GL_STENCIL_TEST);
    glStencilMask(252);
    glClearStencil(0);
    mplane_t *planes[4]={plane};
    int floors=count?RseFloors(e,rays,count,planes):1;
    int serial=0;
    for(int f=0;f<floors;f++){
        plane=planes[f];
        for(int j=-taps;j<count;j++){
            float dir[3]={j<0?contact[j+taps][0]:rays[j].x,j<0?contact[j+taps][1]:rays[j].y,1};
            float denom=DotProduct(dir,plane->normal);
            if(denom*plane->normal[2]<.32f)continue;
            aliasinstance_t *p=&ibuf.inst[0];
            *p=pose;
            p->padding=j<0;
            for(int col=0;col<4;col++){
                float h=0;
                for(int k=0;k<3;k++)h+=plane->normal[k]*pose.worldmatrix[4*k+col];
                if(col==3)h-=plane->dist;
                if(j<0)p->incident[col]=h/plane->normal[2];
                for(int k=0;k<3;k++)p->worldmatrix[4*k+col]-=dir[k]*h/denom;
            }
            memset(p->lightcolor,0,sizeof p->lightcolor);
            p->alpha=j<0?(taps==1?.20f:.090f):rays[j].alpha;
            ibuf.ent=e;
            ibuf.count=1;
            // Два смещения глубины ограничивают тень узкой полосой вокруг
            // поверхности. Нижние уровни за обрывом не получают её силуэт.
            if(serial%63==0)glClear(GL_STENCIL_BUFFER_BIT);
            int ref=4*(1+serial++%63);
            rseProjecting=true;
            GL_PolygonOffset(2);
            glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
            glStencilFunc(GL_ALWAYS,ref,252);
            glStencilOp(GL_KEEP,GL_REPLACE,GL_KEEP);
            aliasinstance_t projected=*p;
            R_FlushAliasInstances(false);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            GL_PolygonOffset(-2);
            glStencilFunc(GL_EQUAL,ref,252);
            glStencilOp(GL_KEEP,GL_KEEP,GL_ZERO);
            *p=projected;
            ibuf.ent=e;
            ibuf.count=1;
            R_FlushAliasInstances(false);
            rseProjecting=false;
        }
    }
    GL_PolygonOffset(OFFSET_NONE);
    glStencilMask(~0u);
    glDisable(GL_STENCIL_TEST);
}
