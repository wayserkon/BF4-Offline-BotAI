/* Probe a missing cardinal edge. Never mutate the engine navigation cache.
   Only the worker snapshot gets the temporary link. The game thread checks
   the gap again before accepting any path that needs it. */
typedef struct {int a,b,d,open,hits;unsigned next,until,blast;} BPOEdge;
static BPOEdge bpo_edges[64];
static unsigned bpo_epoch,bpo_cursor,bpo_fireUntil;
static float bpo_fire[3];
static void bpo_blast(const float *p){
    if(!p || !sane_pos(p))return;
    memcpy(bpo_fire,p,12);bpo_fireUntil=H->frame+65;
}
static int bpo_clear(int a,int b){
    float p[3],q[3];bpn_pos(&bpn_map,a,p);bpn_pos(&bpn_map,b,q);
    if(!bf_floor_link(p,q) || !nav_segment_clear(nav_ray,p,q))return 0;
    for(int j=1;j<=3;j++){
        float t=j*.25f;
        float high[]={p[0]+(q[0]-p[0])*t,p[1]+(q[1]-p[1])*t+.54f,p[2]+(q[2]-p[2])*t};
        float low[]={high[0],high[1]-1.02f,high[2]},floor[3],normal[3];
        if(ray_hit(high,low,floor,normal)<=0 || normal[1]<.73f ||
           nav_is_water(g_nav,floor[0],floor[1],floor[2]))return 0;
        high[1]=floor[1]+1.85f;floor[1]+=.1f;
        if(!bf_line_open(floor,high))return 0;
    }
    return 1;
}
static void bpo_publish(BPOEdge *e,int open){
    if(bpn_changed>94)return;
    e->open=open;e->hits=0;
    bpn_dirty[bpn_changed++]=e->a;bpn_dirty[bpn_changed++]=e->b;
    bot_log("opening: active=%d after_throw=%d",open,e->blast!=0);
}
static void bpo_links(int id){
    if(bpo_epoch!=bpn_map.serial || !bpn_map.v[id].links || bpn_map.v[id].links&BPN_WATER)return;
    for(int i=0;i<64;i++){
        BPOEdge *e=bpo_edges+i;
        if(!e->open || (id!=e->a && id!=e->b))continue;
        int d=id==e->a?e->d:(e->d+4)&7,v=id==e->a?e->b:e->a;
        if(bpn_step(&bpn_map,id,d)<0)bpn_map.v[id].links|=(1u+v%6)<<(3*d);
    }
}
static int bpo_validate(int a,int b){
    for(int i=0;i<64;i++){
        BPOEdge *e=bpo_edges+i;
        if(e->open && ((a==e->a && b==e->b)||(a==e->b && b==e->a))){
            if(bpo_clear(a,b))return 1;
            bpo_publish(e,0);return 0;
        }
    }
    return 0;
}
static void bpo_tick(void){
    if(!bpn_ready() || !bp_active || !H->botCount)return;
    unsigned f=H->frame;
    if(bpo_epoch!=bpn_map.serial){
        memset(bpo_edges,0,sizeof bpo_edges);
        bpo_epoch=bpn_map.serial;bpo_fireUntil=0;
    }
    for(int j=0;j<64;j++){
        BPOEdge *e=bpo_edges+j;
        if(!e->until || e->next>f)continue;
        if(!e->open && f>e->until){*e=(BPOEdge){0};continue;}
        int pass=bpo_clear(e->a,e->b);
        if(pass && !e->open && ++e->hits>=2)bpo_publish(e,1);
        if(!pass){e->hits=0;if(e->open)bpo_publish(e,0);}
        e->next=f+(e->hits?16:e->open?180:96);
        return;
    }
    int blast=f<bpo_fireUntil;
    if(!blast && f%5)return;
    unsigned r=bf_mix(f+711);
    int bot=r%H->botCount;
    if(!blast && !bp_team[bot].mobile)return;
    const float *p=blast?bpo_fire:bp_team[bot].position;
    int root=nav_nearest_node(g_nav,p[0],p[1],p[2]);
    if(root<0)return;
    int x=root/6%bpn_map.w+(int)((r>>9)%5)-2,z=root/6/bpn_map.w+(int)((r>>15)%5)-2;
    int d=r&256?0:2;
    if(x<0 || z<0 || x+1>=bpn_map.w || z+1>=bpn_map.h)return;
    for(int a=(z*bpn_map.w+x)*6;a<(z*bpn_map.w+x)*6+6;a++){
        if(!bpn_map.v[a].links || bpn_map.v[a].links&BPN_WATER ||
           fabsf(bpn_map.v[a].y-p[1])>1.8f || bpn_step(&bpn_map,a,d)>=0)continue;
        int first=a/6*6+(d?bpn_map.w:1)*6;
        for(int b=first;b<first+6;b++){
            if(!bpn_map.v[b].links || bpn_map.v[b].links&BPN_WATER ||
               fabsf(bpn_map.v[a].y-bpn_map.v[b].y)>.34f || bpn_step(&bpn_map,b,d+4)>=0)continue;
            for(int j=0;j<64;j++)if(bpo_edges[j].a==a && bpo_edges[j].b==b && bpo_edges[j].until){
                if(blast)bpo_edges[j].blast=f;
                return;
            }
            float u[3],v[3];bpn_pos(&bpn_map,a,u);bpn_pos(&bpn_map,b,v);
            u[1]+=1;v[1]+=1;
            if(bf_line_open(u,v))return;
            for(int j=0;j<64;j++){
                BPOEdge *e=bpo_edges+(bpo_cursor++%64);
                if(e->open)continue;
                *e=(BPOEdge){.a=a,.b=b,.d=d,.next=f+125,.until=f+1500,.blast=blast?f:0};
                return;
            }
        }
    }
}
