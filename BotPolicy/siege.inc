/* Strategy-thread state. Workers receive only the committed role and level. */
typedef struct {
    BPSiege pressure;
    unsigned wave,gapWave;
    int gapSquad,gapSide;
    int front,deep,isolated,held;
    float origin[3];
    unsigned char role[33];
    signed char wing[33];
} BPBreakout;
static BPBreakout bp_breakout[3];
typedef struct {
    char *body;
    int side,squad;
    float push;
    unsigned spawn;
    BPCorridor outer;
} BPRush;
static BPRush bp_rush[MAX_BOTS];
static void bp_incursion_reset(void);
static void bp_siege_reset(void){
    bf_screen_reset();
    memset(bp_breakout,0,sizeof bp_breakout);
    memset(bp_rush,0,sizeof bp_rush);
    bp_incursion_reset();
    memset(bp_orders,0,sizeof bp_orders);
    memset(bp_march,0,sizeof bp_march);
    bpl_reset();
    memset(bp_command,0,sizeof bp_command);
    memset(bp_directive,0,sizeof bp_directive);
}
static float bp_siege_level(int team){
    if(team<1 || team>2 || !g_brain || g_flagN<2)return 0;
    BPSiege *s=&bp_breakout[team].pressure;
    return H->frame-s->last<=240?s->level:0;
}
static int bp_siege_role(int team,int sq){
    return sq>0 && sq<=32 && bp_siege_level(team)>=.18f?bp_breakout[team].role[sq]:0;
}
static float bp_siege_push(int i){
    if((unsigned)i>=MAX_BOTS)return 0;
    BPTeam *s=bp_team+i;
    return s->mobile && s->body==bp_rush[i].body && s->team==bp_rush[i].side &&
        s->squad==bp_rush[i].squad && bp_siege_role(s->team,s->squad)?bp_rush[i].push:0;
}

#include "guerrilla.inc"

/* An intact last point may itself be the bottleneck. Count nearby infantry,
   contact and progress at other flags even when the tickets are nearly tied. */
static void bp_break_plan(int t,int total,int held,int enemy,BPFront *z,float cx,float cz){
    unsigned f=H->frame;
    BPBreakout *b=bp_breakout+t;
    b->held=held;
    int alive=0,home=0,advanced=0,busy=0,contest=0,targets=0;
    if(!b->pressure.level && (held*3>total || enemy<=held || enemy*2<total)){
        b->pressure=(BPSiege){0};return;
    }
    int legal[32],next[MAX_BOTS];
    float nearest[MAX_BOTS];
    for(int k=0;k<32;k++)if(bp_flags[k].valid){
        BPFlag *a=bp_flags+k;
        if(flag_ours(k,t) || bp_guarded(k,t)){
            if(a->state[t]==BP_LOSING || a->state[t]==BP_CONTEST || a->alert[t].directed)contest=1;
        }else legal[targets++]=k;
    }
    unsigned valid=0;
    for(int j=0;j<targets;j++)valid|=1u<<legal[j];
    for(int i=0;i<H->botCount;i++){
        BPTeam *m=bp_team+i;next[i]=-1;
        if(m->team!=t || !m->mobile || DRIVE(i)->manual)continue;
        alive++;busy+=DRIVE(i)->enemy!=NULL || bp_since_hit(i)<120;
        float nearestTarget=1e6f,own=1e6f;
        for(int k=0;k<32;k++)if(bp_flags[k].valid){
            float d=bp_metres(m->position,bp_flags[k].pos);
            if(!(valid&(1u<<k)))own=fminf(d,own);
            else if(d<nearestTarget){nearestTarget=d;next[i]=k;}
        }
        nearest[i]=nearestTarget;
        home+=own<46 && own<nearestTarget;
        advanced+=nearestTarget<32;
    }
    float old=b->pressure.level;
    float level=bp_siege_sample(&b->pressure,f,total,held,enemy,alive,home,busy,advanced,contest);
    if(level<.18f || !targets){
        if(b->wave)bot_log("siege: end team=%d held=%d advanced=%d",t,held,advanced);
        b->wave=0;memset(b->role,0,sizeof b->role);memset(b->wing,0,sizeof b->wing);
        return;
    }
    BPWave squads[33]={0};
    float odds[MAX_BOTS]={0};
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;int sq=s->squad;
        if(next[i]<0 || sq<1 || sq>32)continue;
        int around=0,fight=0,ahead=0;
        float *goal=bp_flags[next[i]].pos;
        for(int j=0;j<H->botCount;j++){
            BPTeam *p=bp_team+j;
            if(i==j || !p->mobile || p->team!=t)continue;
            float d=bp_metres(s->position,p->position);
            if(d<16){around++;fight+=DRIVE(j)->enemy!=NULL;}
            if(d<32 && bp_metres(p->position,goal)<nearest[i]-4)ahead++;
        }
        float hp=soldier_health(s->body);
        odds[i]=nearest[i]>=18?bp_advance_odds(hp,DRIVE(i)->enemy!=NULL,s->medic,
            nearest[i],s->position[1]-goal[1],around,fight,ahead):.5f;
        BPWave *w=squads+sq;
        w->n++;w->odds+=odds[i];
        w->smoke+=bf_grenade[i]==BF_SMOKE && g_nadeLife[i]<2;
    }
    int front=-1,deep=-1;
    float best=1e9f,value=-1e9f;
    for(int j=0;j<targets;j++){
        int k=legal[j];BPFlag *a=bp_flags+k;
        float dist=hypotf(cx-a->pos[0],cz-a->pos[2]);
        if(dist<best){best=dist;front=k;}
    }
    for(int j=0;j<targets;j++){
        int k=legal[j];if(k==front)continue;
        BPFlag *a=bp_flags+k;
        /* Prefer a lightly defended enemy flag beyond the main clash. */
        float d=hypotf(cx-a->pos[0],cz-a->pos[2]);
        float v=18*flag_ours(k,3-t)+.15f*fminf(d-best,140)-.14f*fmaxf(0,d-280)
               -6*z[k].opponents-10*z[k].armor-3*z[k].infantry;
        if(v>value){value=v;deep=k;}
    }
    int fresh=!b->wave || f-b->wave>=1080 || b->isolated!=(!held) || old<.18f || (old<.55f && level>=.55f) ||
        !(valid&(1u<<b->front)) ||
        (b->deep>=0?!(valid&(1u<<b->deep)):deep>=0);
    int anchor=0,port=0,star=0,groups=0;
    for(int q=1;q<=32;q++)if(squads[q].n){
        anchor+=b->role[q]==BP_FRONT;port+=b->wing[q]<0;star+=b->wing[q]>0;groups++;
    }
    if(fresh || !anchor || (groups>=3 && (!port || !star))){
        if(!b->wave || b->front!=front || b->isolated!=(!held)){
            b->origin[0]=cx;b->origin[1]=bp_flags[front].pos[1];b->origin[2]=cz;
            int most=0;
            for(int k=0;k<32;k++)if(bp_flags[k].valid && !(valid&(1u<<k)) &&
                bp_flags[k].friends[t]>most){
                most=bp_flags[k].friends[t];memcpy(b->origin,bp_flags[k].pos,12);
            }
            /* Once the last flag changes hands the centroid may sit
               inside its capture radius. Recover a usable approach axis
               from the rear group on our side of the contested flag. */
            if(!held && deep>=0){
                const float *p=bp_flags[front].pos,*g=bp_flags[deep].pos;
                float dx=g[0]-p[0],dz=g[2]-p[2],len=fmaxf(1,hypotf(dx,dz));
                int n=0;float rear[3]={0};
                for(int i=0;i<H->botCount;i++)if(next[i]==front){
                    const float *a=bp_team[i].position;
                    float x=a[0]-p[0],z=a[2]-p[2],d=-(x*dx+z*dz)/len;
                    if(d<39 || d>160 || fabsf(x*dz-z*dx)>len*48)continue;
                    n++;for(int j=0;j<3;j++)rear[j]+=a[j];
                }
                if(n>=2)for(int j=0;j<3;j++)b->origin[j]=rear[j]/n;
            }
        }
        b->wave=f;b->front=front;b->deep=deep;b->isolated=!held;
        bp_wave_roles(squads,b->role,level,targets,f+t*379u);
        float lateral[33]={0};
        const float *goal=bp_flags[front].pos;
        float dx=goal[0]-b->origin[0],dz=goal[2]-b->origin[2],len=fmaxf(1,hypotf(dx,dz));
        for(int i=0;i<H->botCount;i++)if(next[i]>=0){
            BPTeam *s=bp_team+i;
            if(s->squad>0 && s->squad<=32)
                lateral[s->squad]+=((s->position[0]-b->origin[0])*dz-(s->position[2]-b->origin[2])*dx)/len;
        }
        bp_wave_wings(squads,b->role,lateral,b->wing,f+t*283u);
    }
    int roles[4]={0},ready=0;
    for(int q=1;q<=32;q++)if(squads[q].n){
        if(!b->role[q]){b->role[q]=BP_SPLIT;b->wing[q]=(q&1)?1:-1;}
        roles[b->role[q]]++;
    }
    for(int i=0;i<H->botCount;i++)if(next[i]>=0){
        BPTeam *s=bp_team+i;
        int role=bp_siege_role(t,s->squad);
        float hp=soldier_health(s->body);
        float willingness=bf_unit(.5f+.46f*odds[i]+.12f*(role==BP_FRONT)
            -.13f*(bf_style(i,t)==BF_HOLD)-.10f*(s->medic && s->partner));
        bp_rush[i].body=s->body;bp_rush[i].squad=s->squad;bp_rush[i].side=t;
        bp_rush[i].push=role && hp>=42 && nearest[i]>12?level*willingness:0;
        ready+=bp_rush[i].push>=.5f;
    }
    if(b->wave==f || (f-b->wave)%540==0)
        bot_log("siege: wave team=%d level=%.2f owned=%d enemy=%d alive=%d home=%d busy=%d advanced=%d front=%d deep=%d squads=%d/%d/%d ready=%d",
                t,level,held,enemy,alive,home,busy,advanced,b->front,b->deep,roles[1],roles[2],roles[3],ready);
}
static float bp_siege_target(int t,int sq,int k,BPFront z,const BPIntent *o){
    BPIncursion *oRaid=&bp_raiders[t].order[sq];
    if(bp_incursion_valid(oRaid) && !oRaid->captured)
        return k==oRaid->goal?78.f+fminf(4,z.assigned)*17:0;
    int role=bp_siege_role(t,sq);
    if(!role)return 0;
    BPBreakout *b=bp_breakout+t;
    int goal=role==BP_RAID?b->deep:b->front;
    float bias=role==BP_SPLIT?14:role==BP_RAID?66:55;
    /* Support the first foothold until it actually changes hands.
       Leave raiders free to create a second front. */
    if(b->isolated && role==BP_SPLIT && k==b->front)
        bias+=fmaxf(0,38.f-8*z.assigned-2*z.infantry);
    float prior=o->flag==g_flag[k] && o->since>=b->wave?18:0;
    /* Reserve enough pressure on the near point despite the normal penalty
       for several squads attacking the same flag. Side routes remain free. */
    float weight=bp_siege_level(t);
    if(role!=BP_SPLIT)weight=fmaxf(.68f,weight);
    return weight*(prior+(k==goal?bias+fminf(4,z.assigned)*14:0));
}
