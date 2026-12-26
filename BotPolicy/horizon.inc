/* Offline rollouts only. Follow both soldiers even if the pace controller
   has handed over to combat. Never use a stale soldier after a life change. */
typedef struct {
    BFPair pair;
    unsigned key,other,focus,ms;
    int actor,proxy,alive,close;
} BFWindow;
static BFWindow bf_window[MAX_BOTS][16];

static unsigned bf_score_key(int i){
    char name[40];player_name(H->bots[i],name,sizeof name);
    if(strncmp(name,"[BOT] ",6))return 0;
    unsigned h=2166136261u;
    for(char *p=name;*p;p++)h=(h^(unsigned char)*p)*16777619u;
    return h;
}
static void bf_begin_window(int i,BFPair *w){
    if(H->botCount<=BF_PROXY)return;
    BFWindow *m=&bf_window[i][(w->start/24)%16];
    BPTeam *s=bp_team+BF_PROXY;
    *m=(BFWindow){.pair=*w,.key=bf_score_key(i),.other=bf_score_key(w->buddy),
        .focus=bf_score_key(BF_PROXY),.ms=GetTickCount(),.actor=i,.proxy=BF_PROXY,
        .alive=3,.close=s->mobile && s->team==w->team && bp_metres(s->position,w->p)<22 &&
        fabsf(s->position[1]-w->p[1])<3};
}
static void bf_finish_windows(void){
    unsigned f=H->frame;
    for(int i=0;i<H->botCount;i++){
        if((f+7*i)%12)continue;
        for(int k=0;k<16;k++){
            BFWindow *m=bf_window[i]+k;
            BFPair *w=&m->pair;int b=w->buddy;
            if(!w->start)continue;
            unsigned age=f-w->start;
            if(age>360 || b>=H->botCount || !bp_active){w->start=0;continue;}
            if(!age)continue;
            if((m->alive&1) && player_soldier(H->bots[i])!=w->self)m->alive&=~1;
            if((m->alive&2) && player_soldier(H->bots[b])!=w->mate)m->alive&=~2;
            if((m->alive&1) && DRIVE(i)->enemy)w->seen=1;
            if((m->alive&2) && DRIVE(b)->enemy)w->cover=1;
            if(age!=360)continue;
            unsigned at=w->start;w->start=0;
            if(m->key!=bf_score_key(i)||m->other!=bf_score_key(b)||
               w->team!=player_team(H->bots[i])||w->team!=player_team(H->bots[b])||
               player_vehicle(H->bots[i])||player_vehicle(H->bots[b]))continue;
            float p[3],q[3];memcpy(p,w->p,12);memcpy(q,w->q,12);
            if(((m->alive&1) && !safe_read(w->self+OFF_SOLDIER_POS,p,12)) ||
               ((m->alive&2) && !safe_read(w->mate+OFF_SOLDIER_POS,q,12)) ||
               !sane_pos(p)||!sane_pos(q)||bp_metres(p,w->p)>52||bp_metres(q,w->q)>52)continue;
            bot_log("coopD %u %d %u %lu %u %u %u %d %d %d %d %d %.2f %.2f %.2f",
                 at,i,m->ms,(unsigned long)GetTickCount(),m->key,m->other,m->focus,m->proxy,
                 m->close,m->alive,w->seen,w->cover,
                 (p[0]-w->p[0])*w->dx+(p[2]-w->p[2])*w->dz,
                 (q[0]-w->q[0])*w->dx+(q[2]-w->q[2])*w->dz,bp_metres(p,q));
        }
    }
}
