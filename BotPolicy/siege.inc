/* Strategy-thread state. Workers receive only the committed role and level. */
typedef struct {
    BPSiege pressure;
    unsigned wave;
    int front,deep,isolated;
    float origin[3];
    unsigned char role[33];
    signed char wing[33];
} BPBreakout;
static BPBreakout bp_breakout[3];
typedef struct {
    char *body,*flag;
    int side,sq,goal;
    unsigned review,until,lastGain,draw;
    float intent,best,originDistance;
} BPRaid;
static BPRaid bp_raids[MAX_BOTS];
static struct { char *body; int side,squad; float push; } bp_rush[MAX_BOTS];
static void bp_siege_reset(void){
    bf_screen_reset();
    memset(bp_breakout,0,sizeof bp_breakout);
    memset(bp_rush,0,sizeof bp_rush);
    memset(bp_raids,0,sizeof bp_raids);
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

static int bp_raid_goal(int i){
    if((unsigned)i>=MAX_BOTS || !g_brain)return -1;
    BPRaid *r=bp_raids+i;BPTeam *s=bp_team+i;
    int k=r->goal;
    if(!r->flag || r->until<=H->frame || r->until-H->frame>4800 || !s->mobile ||
       (s->medic && s->human) ||
       r->body!=s->body || r->side!=s->team || r->sq!=s->squad || (unsigned)k>=32 || k>=g_flagN ||
       !bp_flags[k].valid || g_flag[k]!=r->flag || bp_flags[k].identity!=r->flag ||
       DRIVE(i)->manual || flag_ours(k,r->side) || bp_guarded(k,r->side))return -1;
    return k;
}
static float bp_raid_drive(int i){
    return bp_raid_goal(i)>=0?bp_raids[i].intent:0;
}
static int bp_raid_local(int k,int t,const float *p){
    if(k<0)return 0;
    BPFlag *a=bp_flags+k;
    return bp_raid_sector(bp_metres(p,a->pos),p[1]-a->pos[1],
        a->state[t]==BP_TAKING || a->state[t]==BP_CONTEST);
}
/* A raid may outlast the siege. It ends on a death, a changed objective,
   stalled progress, or capture. A new roll requires a
   fresh window. Home-centred distance alone would count a retreat as a raid. */
static void bp_raid_update(int t,const BPFront *z){
    unsigned f=H->frame;
    BPBreakout *b=bp_breakout+t;
    float level=bp_siege_level(t),hot[3]={0},all[3]={0};
    int contacts=0,alive=0,active=0;
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;BPRaid *r=bp_raids+i;
        if(s->team!=t)continue;
        if(!s->mobile || r->body!=s->body || r->side!=t || r->sq!=s->squad)
            *r=(BPRaid){.body=s->body,.side=t,.sq=s->squad};
        if(!s->mobile)continue;
        alive++;
        int fight=DRIVE(i)->enemy!=NULL;contacts+=fight;
        for(int a=0;a<3;a++){all[a]+=s->position[a];if(fight)hot[a]+=s->position[a];}
        if(!r->flag)continue;
        int k=bp_raid_goal(i);
        float d=k<0?0:bp_metres(s->position,bp_flags[k].pos);
        if(k>=0 && d<r->best-5){r->lastGain=f;r->best=d;}
        if(k>=0 && bp_raid_local(k,t,s->position) &&
           (bp_flags[k].state[t]==BP_TAKING || bp_flags[k].state[t]==BP_CONTEST))
            r->lastGain=f;
        if(k<0 || f-r->lastGain>=900 || soldier_health(s->body)<33){
            bot_log("siege: raid_end b=%d team=%d goal=%d valid=%d distance=%.1f",i,t,r->goal,k>=0,d);
            r->flag=NULL;r->review=f+540;
        }else active++;
    }
    if(level<.32f || !b->wave || alive<4)return;
    for(int a=0;a<3;a++)hot[a]=contacts>=2?hot[a]/contacts:all[a]/alive;
    /* Rotate candidate order instead of favouring low slot numbers. */
    int count=H->botCount;
    for(int j=0;j<count && active<(alive+2)/3;j++){
        int i=(j+f/180)%count;
        BPTeam *s=bp_team+i;BPRaid *r=bp_raids+i;
        if(!s->mobile || s->team!=t || r->flag || f<r->review || s->squad<1 ||
           (s->medic && s->human) || DRIVE(i)->manual || DRIVE(i)->enemy || bp_since_hit(i)<90 ||
           g_reviving[i] || g_giveOn[i] || g_placeAt[i] || g_boardUntil[i])continue;
        float *p=s->position,hp=soldier_health(s->body);
        int role=bp_siege_role(t,s->squad);
        if(!role || hp<46 || bp_metres(p,b->origin)<26)continue;
        float offset=bp_metres(p,hot),score[32],pred[32];
        int nearby=0,busy=0;
        for(int m=0;m<count;m++){
            BPTeam *a=bp_team+m;
            if(i!=m && a->mobile && a->team==t && bp_metres(p,a->position)<16){
                nearby++;busy+=DRIVE(m)->enemy!=NULL;
            }
        }
        int options=0;
        for(int k=0;k<32;k++){
            BPFlag *a=bp_flags+k;score[k]=-INFINITY;
            if(!a->valid || flag_ours(k,t) || bp_guarded(k,t))continue;
            float d=bp_metres(p,a->pos),separation=bp_metres(a->pos,hot);
            if(d<24 || bp_metres(b->origin,a->pos)-d<18 || separation<42)continue;
            int allies=0,fire=0;
            for(int m=0;m<count;m++){
                BPTeam *c=bp_team+m;
                if(!c->mobile || c->team!=t)continue;
                float gap=bp_metres(c->position,a->pos);
                allies+=gap<32;fire+=gap<44 && DRIVE(m)->enemy;
            }
            float y=bp_raid_logit(hp,0,nearby,busy,offset,d,a->pos[1]-p[1],separation,fire,allies);
            pred[k]=1.f/(1.f+expf(-y));
            score[k]=y+1.35f*bf_unit(separation/190)+.45f*flag_ours(k,3-t)-
                .48f*fire-.18f*allies-.53f*z[k].opponents-.9f*z[k].armor-
                .007f*fmaxf(d-220,0);
            options++;
        }
        if(!options)continue;
        r->review=f+540;r->draw=bf_mix(1493u*i+f*173u+t);
        float mass,stay=1.22f-.65f*level+(role==BP_FRONT?1.1f:role==BP_RAID?-.55f:0);
        int goal=bp_raid_sample(score,stay,r->draw,&mass);
        bot_log("siege: raid_draw b=%d team=%d options=%d chance=%.2f goal=%d progress=%.2f",
            i,t,options,mass,goal,goal>=0?pred[goal]:0);
        if(goal<0)continue;
        r->intent=bf_unit(.36f*mass+.52f*pred[goal]+.24f*bf_unit(offset/50));
        r->lastGain=f;r->goal=goal;r->flag=bp_flags[goal].identity;
        r->best=bp_metres(p,bp_flags[goal].pos);
        r->until=f+bp_raid_duration(r->best);
        /* Keep the original barrier even if the front moves during the raid. */
        r->originDistance=bp_metres(b->origin,bp_flags[goal].pos);active++;
    }
}

/* At most one pass/fight draw per foe and mission. Never skip a close
   contact, an attacker, an explicit hunt or a recent hit. */
static int bp_raid_pass(int i,const char *foe,float distance,float x,float z,const float *p){
    int k=bp_raid_goal(i);
    if(k<0 || distance<18 || bp_since_hit(i)<150)return 0;
    float *g=bp_flags[k].pos,dx=g[0]-p[0],dz=g[2]-p[2];
    if(hypotf(dx,dz)<24)return 0;
    float heading=(x*dx+z*dz)/fmaxf(1,hypotf(dx,dz)*hypotf(x,z));
    BPRaid *r=bp_raids+i;
    return bp_pass_contact(r->intent,distance,heading,0,bf_mix(r->draw+(unsigned)(uintptr_t)foe*3919u));
}

/* An intact last point may itself be the bottleneck. Count nearby infantry,
   contact and progress at other flags even when the tickets are nearly tied. */
static void bp_break_plan(int t,int total,int held,int enemy,BPFront *z,float cx,float cz){
    unsigned f=H->frame;
    BPBreakout *b=bp_breakout+t;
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
