/* Sample only on the strategy thread. One observation per original squad
   member, not one per path query. The feedback window is three reviews. */
typedef struct {
    char *body;
    unsigned spawn;
    int slot,passed;
    float first,p[3];
} BPLRunner;
typedef struct {
    BPCorridor leg;
    BPLRunner runner[5];
    unsigned since;
    int count,passed,added,applied;
    float x[BF_DIM];
} BPLRun;
static BPLRun bpl_runs[3][33];
static BPLCoverage bpl_coverage[3][32][32];
static BFRouter bpl_route[3],bpl_height[3],bpl_shape[2];
static void bpl_reset(void){
    memset(bpl_runs,0,sizeof bpl_runs);
    memset(bpl_coverage,0,sizeof bpl_coverage);
    for(int j=0;j<3;j++){
        bf_router_reset(bpl_route+j);bf_router_reset(bpl_height+j);
        if(j<2)bf_router_reset(bpl_shape+j);
    }
}
/* Project into the fixed flag-to-flag frame. Height is relative to the
   grade, so a sloping street does not automatically count as a tunnel. */
static float bpl_project(BPCorridor a,const float *p,float *out){
    const float *u=bp_flags[a.from].pos,*v=bp_flags[a.to].pos;
    float dx=v[0]-u[0],dz=v[2]-u[2],len=fmaxf(1,hypotf(dx,dz));
    float x=p[0]-u[0],z=p[2]-u[2];
    out[0]=(x*dx+z*dz)/len;
    out[1]=p[1]-u[1]-bf_unit(out[0]/len)*(v[1]-u[1]);
    out[2]=(x*dz-z*dx)/len;
    return len;
}
static int bpl_matches(BPCorridor a,BPCorridor b){
    return a.start && a.start==b.start && a.end==b.end && a.sign==b.sign;
}
static void bpl_review(int t){
    unsigned f=H->frame;
    for(int q=1;q<=32;q++){
        BPLRun *r=&bpl_runs[t][q];
        if(!r->count)continue;
        BPCorridor a=r->leg;
        if(!bp_active || f-r->since>720 || bp_flags[a.from].identity!=a.start ||
           bp_flags[a.to].identity!=a.end || !bp_flags[a.from].valid || !bp_flags[a.to].valid){
            r->count=0;continue;
        }
        float gain=0,health=0;int ahead=0;
        for(int j=0;j<r->count;j++){
            BPLRunner *s=r->runner+j;
            int i=s->slot;BPTeam *m=bp_team+i;
            if(!s->body || i>=H->botCount || !m->mobile || s->body!=m->body || s->spawn!=bp_spawned[i] ||
               m->team!=t || m->squad!=q || DRIVE(i)->manual || player_vehicle(H->bots[i])){
                s->body=NULL;continue;
            }
            float p[3],length=bpl_project(a,m->position,p);
            if(!isfinite(p[0]+p[1]+p[2]) || bp_metres(s->p,p)>29){s->body=NULL;continue;}
            float delta=p[0]-s->first;
            int lane=bpl_passage(s->p,p,length);
            if(!s->passed && lane>=0 && delta>=7 && lane%3==a.sign+1){
                s->passed=1;r->passed++;
                r->added|=bpl_open(&bpl_coverage[t][a.from][a.to],lane,f);
            }
            memcpy(s->p,p,sizeof s->p);
            gain+=bf_unit(delta/28);
            ahead+=delta>=12;
            health+=.5f+.5f*bf_unit(soldier_health(m->body)/100);
        }
        if(f-r->since<540)continue;
        float n=r->count;
        float y=bpl_reward(gain/n,health/n,ahead>=2?ahead/n:0,r->passed,r->added);
        bf_learn(bpl_route+(a.sign+1),r->x,y);
        if(r->applied){
            bf_learn(bpl_height+(a.altitude+1),r->x,y);
            if(r->count>1)bf_learn(bpl_shape+(a.join>0),r->x,y);
        }
        if(bpg_trial)bot_log("squadroute: team=%d squad=%d from=%d to=%d wing=%d level=%d join=%d used=%d n=%d crossed=%d new=%d reward=%.3f",
            t,q,a.from,a.to,a.sign,a.altitude,a.join,r->applied,r->count,r->passed,r->added,y);
        r->count=0;
    }
}
static void bpl_begin(int t,int q,BPCorridor *leg,const float *x){
    BPLRun *r=&bpl_runs[t][q];
    if(r->count && bpl_matches(r->leg,*leg)){
        leg->altitude=r->leg.altitude;leg->join=r->leg.join;
        leg->epoch=r->since;return;
    }
    if(!bp_active || !leg->start)return;
    unsigned f=H->frame,seed=bf_mix(f+q*881u+t*1493u);
    leg->epoch=f;
    if(leg->sign){
        leg->altitude=bpl_draw(bpl_height,3,x,seed)-1;
        leg->join=bpl_draw(bpl_shape,2,x,bf_mix(seed))?1:-1;
    }
    *r=(BPLRun){.leg=*leg,.since=f};
    memcpy(r->x,x,sizeof r->x);
    for(int i=0;i<H->botCount && r->count<5;i++){
        BPTeam *s=bp_team+i;
        if(!s->mobile || s->team!=t || s->squad!=q || DRIVE(i)->manual ||
           player_vehicle(H->bots[i]) || bp_raid_goal(i)>=0)continue;
        BPLRunner *m=&r->runner[r->count];
        float length=bpl_project(*leg,s->position,m->p);
        if(m->p[0]< -30 || m->p[0]>length-16 || fabsf(m->p[2])>48)continue;
        m->slot=i;m->body=s->body;m->spawn=bp_spawned[i];m->first=m->p[0];
        r->count++;
    }
}
