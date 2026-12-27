/* Strategic thread only. One decision per squad, one progress snapshot
   per team. Each soldier retains independent cover and contact choices. */
typedef struct {
    char *flag;
    int goal,anchored,support;
    unsigned until,draw,review,lastGain,captured;
    float intent,best,front,origin[3];
} BPIncursion;
typedef struct {
    char *body;
    unsigned frame,spawn;
    float pos[3];
} BPLastAdvance;
typedef struct {
    char *home;
    int index;
    unsigned frame;
    float stall;
    BPContactLine line;
    BPLastAdvance past[MAX_BOTS];
    BPIncursion order[33];
} BPRaidTeam;
static BPRaidTeam bp_raiders[3];
static BPIncursion bp_join_order[MAX_BOTS];
static unsigned bp_joined[MAX_BOTS];
static void bp_incursion_reset(void){
    memset(bp_raiders,0,sizeof bp_raiders);
    memset(bp_join_order,0,sizeof bp_join_order);
    memset(bp_joined,0,sizeof bp_joined);
    bp_relay_reset();
}
static int bp_incursion_valid(const BPIncursion *o){
    int k=o->goal;
    return o->flag && o->until>H->frame && o->until-H->frame<=4800 &&
        (unsigned)k<32 && k<g_flagN && bp_flags[k].valid &&
        g_flag[k]==o->flag && bp_flags[k].identity==o->flag;
}
static float bp_infiltration(int team,int squad){
    if(!g_brain || team<1 || team>2 || squad<1 || squad>32)return 0;
    BPIncursion *o=&bp_raiders[team].order[squad];
    return bp_incursion_valid(o)?o->intent*(o->captured?.55f:1.f):0;
}
/* Use current team reports. A single isolated spot cannot move a line.
   Project a median contact depth towards each plausible distant flag.
   Contacts perpendicular to that direction do not establish a front. */
static void bp_contact_line(int t,unsigned legal,const float *hot){
    BPRaidTeam *r=bp_raiders+t;
    const float *origin=bp_flags[r->index].pos;
    float high=0;
    for(int k=0;k<32;k++)if(legal&(1u<<k)){
        BPFlag *a=bp_flags+k;
        if(k==r->index || !a->valid || bp_guarded(k,t))continue;
        float x=a->pos[0]-origin[0],z=a->pos[2]-origin[2],len=hypotf(x,z);
        if(len<55)continue;
        x/=len;z/=len;
        float line[MAX_BOTS];int n=0;
        for(int i=0;i<H->botCount;i++){
            BPTeam *s=bp_team+i;
            if(!s->mobile || s->team!=t || !s->reported || H->frame-s->reported>150)continue;
            float u=s->contact[0]-origin[0],v=s->contact[2]-origin[2],d=u*x+v*z;
            if(!isfinite(d) || d< -40 || d>len+40 || fabsf(u*z-v*x)>64)continue;
            int j=n++;
            while(j && line[j-1]>d){line[j]=line[j-1];j--;}
            line[j]=d;
        }
        if(n<2)continue;
        float front=.5f*(line[(n-1)/2]+line[n/2]);
        float centre=(hot[0]-origin[0])*x+(hot[2]-origin[2])*z;
        if(front>len-15 || centre>len+20)continue;
        float quality=fminf(n,8)+bf_unit((len-front)/150)+.3f*flag_ours(k,3-t);
        if(quality<=high)continue;
        high=quality;
        r->line=(BPContactLine){.home=r->home,.target=a->identity,.last=H->frame,
            .start=r->index,.goal=k,.dx=x,.dz=z,.front=front,.length=len,
            .confidence=n>=4?1.f:.85f};
        memcpy(r->line.origin,origin,12);
    }
}
static int bp_current_line(int team){
    BPContactLine *l=&bp_raiders[team].line;
    return l->last && H->frame-l->last<=540 && l->start<g_flagN && l->goal<g_flagN &&
        l->home==g_flag[l->start] && l->target==g_flag[l->goal] &&
        bp_flags[l->goal].valid && !flag_ours(l->goal,team) && !bp_guarded(l->goal,team);
}
static float bp_foothold(int team,const float *pos){
    if(!g_brain || !pos || team<1 || team>2)return 0;
    BPContactLine *l=&bp_raiders[team].line;
    int fresh=bp_current_line(team);
    float best=fresh?bp_behind(l,pos,H->frame):0;
    for(int q=1;q<=32;q++){
        BPIncursion *o=&bp_raiders[team].order[q];
        if(!bp_incursion_valid(o))continue;
        float barrier=fresh && o->goal==l->goal?l->front:o->front;
        float depth=bp_depth(o->origin,bp_flags[o->goal].pos,pos,barrier);
        best=fmaxf(best,depth*(.7f+.3f*o->intent));
    }
    return best;
}
static BPIncursion *bp_raid_order(int i){
    BPTeam *s=bp_team+i;
    if(bp_infiltration(s->team,s->squad)>0)return &bp_raiders[s->team].order[s->squad];
    if(bp_incursion_valid(bp_join_order+i) && bp_joined[i]==bp_spawned[i] && bp_relay(i)>0)
        return bp_join_order+i;
    return NULL;
}
/* Enemy scans call this once per potential contact. Check the cached
   order before any vehicle or flag reads, and validate only once. */
static BPIncursion *bp_active_raid(int i){
    if((unsigned)i>=MAX_BOTS || !g_brain)return NULL;
    BPTeam *s=bp_team+i;
    if(!s->mobile || s->team<1 || s->team>2 || (s->medic && s->human) ||
       DRIVE(i)->manual)return NULL;
    BPIncursion *o=bp_raid_order(i);
    if(!o || player_vehicle(H->bots[i]) || flag_ours(o->goal,s->team) ||
       bp_guarded(o->goal,s->team))return NULL;
    return o;
}
static int bp_raid_goal(int i){
    BPIncursion *o=bp_active_raid(i);
    return o?o->goal:-1;
}
static float bp_raid_origin(int i){
    BPIncursion *o=bp_active_raid(i);
    return o?bp_metres(o->origin,bp_flags[o->goal].pos):0;
}
static float bp_raid_resolve(const BPIncursion *o){
    return o?bf_unit(o->intent+.18f*(o->anchored && o->support<3)):0;
}
static float bp_raid_drive(int i){
    return bp_raid_resolve(bp_active_raid(i));
}
static float bp_disengage(int i){
    BPIncursion *o=bp_active_raid(i);
    if(!o)return 0;
    float depth=bp_depth(o->origin,bp_flags[o->goal].pos,bp_team[i].position,o->front);
    return bp_raid_resolve(o)*(.28f+.67f*depth)*(o->support<3?1.f:.58f);
}
static int bp_raid_local(int k,int t,const float *p){
    if(k<0)return 0;
    BPFlag *a=bp_flags+k;
    return bp_raid_sector(bp_metres(p,a->pos),p[1]-a->pos[1],
        a->state[t]==BP_TAKING || a->state[t]==BP_CONTEST);
}

/* Freeze the origin and projected contact line when an order starts.
   Keep a captured point as a reinforcement option briefly. A nearby
   default birth is evidence of access to the area, not the spawn type. */
static int bp_incursion_review(int t,int q,int override){
    BPIncursion *o=&bp_raiders[t].order[q];
    unsigned f=H->frame;
    if(!o->flag)return 0;
    int k=o->goal,anchor=-1,nearby=0;
    const char *end=override?"command":!bp_incursion_valid(o)?"expired":NULL;
    if(!end){
        BPFlag *a=bp_flags+k;
        for(int i=0;i<H->botCount;i++){
            BPTeam *s=bp_team+i;
            if(s->team!=t || !s->mobile || player_vehicle(H->bots[i]))continue;
            const float *p=s->position;
            float gap=bp_metres(p,a->pos);
            if(gap<38 && fabsf(p[1]-a->pos[1])<4)nearby++;
            if(s->squad!=q || DRIVE(i)->manual)continue;
            if(gap<o->best-5){o->lastGain=f;o->best=gap;}
            if(bp_depth(o->origin,a->pos,p,o->front)>0)anchor=i;
            if(bp_raid_local(k,t,p) && (a->state[t]==BP_TAKING || a->state[t]==BP_CONTEST))
                o->lastGain=f;
        }
        o->support=nearby;
        if(anchor>=0 && !o->anchored)
            bot_log("guerrilla: anchor team=%d squad=%d goal=%d frame=%u b=%d",t,q,k,f,anchor);
        o->anchored=anchor>=0;
        if(flag_ours(k,t)){
            if(!o->captured){
                o->captured=f;o->until=f+1320;
                bot_log("guerrilla: capture team=%d squad=%d goal=%d frame=%u",t,q,k,f);
            }
            if(a->state[t]==BP_OWN && f-o->captured>=180 && bp_rear_spawn(t,a->pos))
                end="regional_spawn";
            else if(f-o->captured>=1080)end="hold_timeout";
        }else{
            if(o->captured){o->lastGain=f;o->captured=0;}
            if(f-o->lastGain>=(o->anchored?1800u:1080u))end="stalled";
        }
    }
    if(!end)return 1;
    bot_log("guerrilla: end team=%d squad=%d goal=%d frame=%u reason=%s",t,q,k,f,end);
    *o=(BPIncursion){.review=f+720};
    return 0;
}
/* After a confirmed arrival, a soldier outside a raiding squad may briefly
   join a deep approach. Otherwise keep the ordinary order and engage from
   the flank. Never turn a single deployment into orders for the whole squad. */
static void bp_join_flank(int t,const BPFront *z){
    BPRaidTeam *r=bp_raiders+t;
    if(!bp_current_line(t))return;
    BPContactLine *l=&r->line;
    int k=l->goal;
    const float *goal=bp_flags[k].pos;
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;
        if(!s->mobile || s->team!=t || s->squad<1 || s->squad>32 ||
           bp_joined[i]==bp_spawned[i] || !bp_relay(i))continue;
        bp_joined[i]=bp_spawned[i];bp_join_order[i]=(BPIncursion){0};
        if(bp_infiltration(t,s->squad)>0 || bp_recall[i] || (s->medic && s->human) ||
           DRIVE(i)->enemy || bp_since_hit(i)<120 || !bp_behind(l,s->position,H->frame))continue;
        int crowd=0,busy=0,fire=0,allies=0;
        for(int j=0;j<H->botCount;j++){
            BPTeam *p=bp_team+j;
            if(!p->mobile || p->team!=t)continue;
            float d=bp_metres(p->position,goal);
            allies+=d<32;fire+=d<44 && DRIVE(j)->enemy;
            if(i!=j && bp_metres(p->position,s->position)<16){
                crowd++;busy+=DRIVE(j)->enemy!=NULL;
            }
        }
        float d=bp_metres(s->position,goal);
        float mid[]={l->origin[0]+l->dx*l->front,s->position[1],l->origin[2]+l->dz*l->front};
        float y=bp_raid_logit(soldier_health(s->body),0,crowd,busy,bp_metres(s->position,mid),
            d,goal[1]-s->position[1],bp_metres(mid,goal),fire,allies);
        float chance=1/(1+expf(-y-.95f*r->stall-.65f*bp_siege_level(t)
            +.4f*z[k].opponents+.3f*allies));
        unsigned draw=bf_mix(bp_spawned[i]+i*7919u);
        int join=d>=18 && draw%1000<1000*chance;
        bot_log("guerrilla: arrival team=%d squad=%d goal=%d frame=%u b=%d join=%d chance=%.2f",
            t,s->squad,k,H->frame,i,join,d>=18?chance:0);
        if(!join)continue;
        bp_join_order[i]=(BPIncursion){.goal=k,.flag=l->target,.until=bp_spawned[i]+720,
            .draw=draw,.anchored=1,.support=allies,.front=l->front,.intent=.52f+.44f*chance};
        memcpy(bp_join_order[i].origin,l->origin,12);
    }
}
static void bp_raid_update(int t,const BPFront *z){
    BPRaidTeam *team=bp_raiders+t;
    unsigned f=H->frame;
    BPDirective *cmd=bp_directive+t;
    int directed=bp_directed(t,cmd->slot,cmd->objective,cmd->defend,f);
    float level=bp_siege_level(t),hot[3]={0},all[3]={0};
    int contacts=0,alive=0,held=0,enemy=0,total=0,available=0,active=0;
    unsigned legal=0;
    int scout[33]={0},sizes[33]={0},assigned[32]={0};
    float readiness[33]={0};
    for(int q=1;q<=32;q++)if(bp_incursion_review(t,q,directed)){
        BPIncursion *o=team->order+q;
        assigned[o->goal]++;active++;
    }
    for(int k=0;k<g_flagN && k<32;k++)if(bp_flags[k].valid){
        total++;held+=flag_ours(k,t);enemy+=flag_ours(k,3-t);
        if(!flag_ours(k,t))legal|=1u<<k;
    }
    if(!legal || directed || total<2){
        team->line=(BPContactLine){0};
        for(int i=0;i<H->botCount;i++)if(bp_team[i].team==t)bp_join_order[i]=(BPIncursion){0};
        return;
    }
    float gains=0,hp=0,range=0,inside=0;
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;
        if(s->team!=t || !s->mobile || player_vehicle(H->bots[i]))continue;
        const float *p=s->position;
        int q=s->squad,fight=DRIVE(i)->enemy!=NULL;
        float life=bf_unit(soldier_health(s->body)/100);
        alive++;contacts+=fight;hp+=life;
        for(int a=0;a<3;a++){all[a]+=p[a];if(fight)hot[a]+=p[a];}
        float dist=INFINITY;int k0=-1;
        for(int k=0;k<32;k++)if(legal&(1u<<k)){
            float d=bp_metres(p,bp_flags[k].pos);
            if(d<dist){dist=d;k0=k;}
        }
        if(k0<0)continue;
        inside+=dist<=18;range+=bf_unit(dist/160);
        BPLastAdvance *a=team->past+i;
        if(a->body==s->body && a->spawn==bp_spawned[i] && f-a->frame>=168 && f-a->frame<=192)
            gains+=bp_metres(a->pos,bp_flags[k0].pos)>=dist+4;
        *a=(BPLastAdvance){.body=s->body,.spawn=bp_spawned[i],.frame=f};
        memcpy(a->pos,p,12);
        if(q<1 || q>32)continue;
        if(!sizes[q]++)available++;
        if(DRIVE(i)->manual || fight || life<.46f || (s->medic && s->human) ||
           bp_since_hit(i)<90 || g_reviving[i] || g_giveOn[i] || g_placeAt[i] ||
           g_boardUntil[i] || bp_recall[i])continue;
        float merit=life+.25f*(bf_grenade[i]==BF_SMOKE)+.17f*(bf_mix(i+f/540)%1000)/1000;
        if(merit>readiness[q]){scout[q]=i;readiness[q]=merit;}
    }
    if(alive<4)return;
    for(int a=0;a<3;a++){all[a]/=alive;hot[a]=contacts>=2?hot[a]/contacts:all[a];}
    float stall=bp_stall_odds(gains/alive,contacts/(float)alive,inside/alive,
        range/alive,hp/alive,held/(float)total,enemy/(float)total);
    int warm=team->frame && f-team->frame<=240;
    team->stall=warm?.55f*team->stall+.45f*stall:.4f;
    team->frame=f;
    if(!team->home || team->index>=g_flagN || team->home!=g_flag[team->index] ||
       !bp_flags[team->index].valid){
        float best=INFINITY;
        for(int k=0;k<32;k++)if(bp_flags[k].valid){
            float d=bp_metres(all,bp_flags[k].pos)+(!flag_ours(k,t) && held?10000:0);
            if(d<best){best=d;team->index=k;team->home=g_flag[k];}
        }
    }
    if(!team->home || !warm || !enemy)return;
    bp_contact_line(t,legal,hot);
    bp_join_flank(t,z);
    if(available<2)return;
    const float *origin=bp_flags[team->index].pos;
    int limit=1+(available>=5 && (level>.38f || team->stall>.61f));
    /* Rotate eligible squads. Even through a sustained lock, at least
       one squad keeps the normal front and its pressure on the enemy. */
    for(int j=0;j<32 && active<limit && active<available-1;j++){
        int q=1+(j+f/180+13*t)%32,i=scout[q],role=bp_siege_role(t,q);
        BPIncursion *o=team->order+q;
        if(!readiness[q] || role==BP_FRONT || o->flag || f<o->review || sizes[q]*2>alive)continue;
        BPTeam *s=bp_team+i;const float *p=s->position;
        float score[32],pred[32],front[32],offset=bp_metres(p,hot);
        int nearby=0,busy=0,options=0;
        for(int m=0;m<H->botCount;m++){
            BPTeam *a=bp_team+m;
            if(i!=m && a->mobile && a->team==t && bp_metres(p,a->position)<16){
                nearby++;busy+=DRIVE(m)->enemy!=NULL;
            }
        }
        for(int k=0;k<32;k++){
            score[k]=-INFINITY;
            if(!(legal&(1u<<k)) || bp_guarded(k,t) || k==team->index)continue;
            BPFlag *a=bp_flags+k;
            float d=bp_metres(p,a->pos),separation=bp_metres(a->pos,hot);
            float dx=a->pos[0]-origin[0],dz=a->pos[2]-origin[2],len=hypotf(dx,dz);
            if(len<55 || d<24 || separation<48 || d>len+85)continue;
            float line=((hot[0]-origin[0])*dx+(hot[2]-origin[2])*dz)/len;
            if(line>len-36)continue;
            front[k]=bp_current_line(t) && team->line.goal==k?
                team->line.front:fmaxf(0,line);
            int allies=0,fire=0;
            for(int m=0;m<H->botCount;m++){
                BPTeam *c=bp_team+m;
                if(!c->mobile || c->team!=t)continue;
                float gap=bp_metres(c->position,a->pos);
                allies+=gap<32;fire+=gap<44 && DRIVE(m)->enemy;
            }
            float y=bp_raid_logit(soldier_health(s->body),0,nearby,busy,offset,d,
                a->pos[1]-p[1],separation,fire,allies);
            pred[k]=1.f/(1.f+expf(-y));
            score[k]=y+1.45f*bf_unit(separation/200)+.45f*flag_ours(k,3-t)-
                .48f*fire-.18f*allies-.53f*z[k].opponents-.9f*z[k].armor-
                .007f*fmaxf(d-220,0)-.85f*assigned[k];
            options++;
        }
        if(!options)continue;
        o->review=f+720;
        unsigned draw=bf_mix(1493u*q+f*173u+t);
        float mass,stay=bp_stay_cost(team->stall,level,role);
        int goal=bp_raid_sample(score,stay,draw,&mass);
        if(bpg_trial)bot_log("siege: raid_draw b=%d team=%d options=%d chance=%.2f goal=%d progress=%.2f squad=%d stall=%.2f level=%.2f frame=%u",
            i,t,options,mass,goal,goal>=0?pred[goal]:0,q,team->stall,level,f);
        if(goal<0)continue;
        float gap=bp_metres(p,bp_flags[goal].pos);
        *o=(BPIncursion){.flag=bp_flags[goal].identity,.goal=goal,.draw=draw,
            .intent=bf_unit(.35f+.35f*mass+.28f*pred[goal]+.15f*level),
            .best=gap,.front=front[goal],.lastGain=f,.until=f+bp_raid_duration(gap)};
        memcpy(o->origin,origin,12);
        bot_log("guerrilla: plan team=%d squad=%d goal=%d frame=%u stall=%.2f level=%.2f chance=%.2f line=%.1f",
            t,q,goal,f,team->stall,level,mass,o->front);
        assigned[goal]++;active++;
    }
}

/* Stable per foe. Never skip a close contact, a current attacker,
   an explicit hunt or someone blocking the approach to the flag. */
static int bp_raid_pass(int i,const char *foe,float distance,float x,float z,const float *p){
    if(distance<18)return 0;
    BPIncursion *o=bp_active_raid(i);
    if(!o || bp_since_hit(i)<150)return 0;
    float *g=bp_flags[o->goal].pos,dx=g[0]-p[0],dz=g[2]-p[2];
    if(hypotf(dx-x,dz-z)<19)return 0;
    float heading=(x*dx+z*dz)/fmaxf(1,hypotf(dx,dz)*hypotf(x,z));
    float drive=bp_raid_resolve(o);
    return bp_pass_contact(drive,distance,heading,0,bf_mix(o->draw+i*7297u+(unsigned)(uintptr_t)foe*3919u));
}
