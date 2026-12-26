/* A delivery belongs to one requester and one life. No health or inventory
   writes. A later HP increase can also be natural regeneration. */
typedef struct {
    char *client,*life,*giver;
    int kind;
    unsigned since,progress;
    float distance;
} BFJob;
static BFJob bf_jobs[MAX_BOTS];
typedef struct {char *life;unsigned until;float before;int kind;} BFWatch;
static BFWatch bf_watch[MAX_BOTS][3];
static unsigned bf_recent[MAX_BOTS][3];
static unsigned bf_voice[3],bf_drop[MAX_BOTS],bf_need[MAX_BOTS][2];
static void bf_request(int i,char *so,int type){
    if(!so || bf_patient[i]!=so)return;
    int team=player_team(H->bots[i]);unsigned f=H->frame;
    bf_need[i][type==ORD_NEED_AMMO]=f;
    if(team>=1 && team<=2 && f-bf_voice[team]>720){
        bf_voice[team]=f;
        int sent=bot_say(i,type==ORD_NEED_AMMO?3:1);
        bot_log("field: request b=%d kind=%d voice=%d",i,type,sent);
    }
}
static float bf_level(int i,int kind){
    char *pl=H->bots[i];int mag,res;
    if(kind==2)return soldier_health(player_soldier(pl));
    return bf_primary(pl,&mag,&res)?mag+res:-1;
}
static void bf_observe(int i,int kind){
    if(i<0 || i>=H->botCount || kind<1 || kind>2)return;
    float value=bf_level(i,kind);
    if(value<0)return;
    bf_watch[i][kind]=(BFWatch){player_soldier(H->bots[i]),H->frame+390,value,kind};
    bf_recent[i][kind]=H->frame+370;
}
static void bf_gain(int i,char *so,BFWatch *w){
    if(!w->until || (H->frame+i)%15)return;
    if(w->life!=so || !so || H->frame>w->until){w->until=0;return;}
    float now=bf_level(i,w->kind);
    if(now>w->before+.5f){
        bot_log("field: gain b=%d kind=%d before=%.1f after=%.1f",i,w->kind,w->before,now);
        bf_need[i][w->kind==1]=0;w->until=0;
    }
}
static void bf_check_gain(int i,char *so){
    bf_gain(i,so,&bf_watch[i][1]);bf_gain(i,so,&bf_watch[i][2]);
}
static int bf_claimed(char *pl,int kind){
    for(int j=0;j<H->botCount;j++)
        if(g_giveOn[j] && bf_jobs[j].client==pl && bf_jobs[j].kind==kind)return 1;
    return 0;
}
static int bf_giver(int i){
    BotDrive *d=DRIVE(i);
    return bp_can_supply(i) && !g_boardUntil[i] && !d->nact && !g_inject[i].n &&
           H->frame>=d->reloadUntil && H->frame>=bf_drop[i];
}
/* Exclude the two soldiers' collision capsules, not the intervening wall. */
static int bf_handoff(const float *p,const float *q){
    float r=hypotf(q[0]-p[0],q[2]-p[2]);
    if(!(r<=16.f) || fabsf(p[1]-q[1])>1.65f)return 0;
    float k=fminf(.35f,.56f/fmaxf(.01f,r)),a[3],b[3];
    for(int j=0;j<3;j++){a[j]=p[j]+(q[j]-p[j])*k;b[j]=q[j]+(p[j]-q[j])*k;}
    a[1]+=1.15f;b[1]+=1.15f;
    return r<.4f || !ray_hit(a,b,NULL,NULL);
}
static int bf_continue(int i){
    BFJob *job=bf_jobs+i;BotDrive *d=DRIVE(i);
    unsigned f=H->frame;
    char *pl=H->bots[i],*so=player_soldier(pl);
    /* Validate membership before following a saved player pointer. */
    char *client=find_player_by_name(g_give[i].who);
    if(!so || so!=job->giver || !client || client!=job->client ||
       player_soldier(client)!=job->life || player_team(pl)!=player_team(client))return -1;
    if(player_vehicle(pl) || player_vehicle(client))return -2;
    if(d->manual || d->enemy || (g_hitAt[i] && f-g_hitAt[i]<85))return -3;
    if(f-job->since>720)return -4;
    float p[3],q[3];
    if(!safe_read(so+OFF_SOLDIER_POS,p,12) || !safe_read(job->life+OFF_SOLDIER_POS,q,12))return 0;
    float r=hypotf(p[0]-q[0],p[2]-q[2]);
    if(!isfinite(r) || fabsf(p[1]-q[1])>4.5f)return -5;
    if(g_give[i].walking){
        if(r+.75f<job->distance){job->distance=r;job->progress=f;}
        if(f-job->progress>174)return -6;
        int k=bot_index(client);
        if(k>=0 && k<H->botCount){
            float value=bf_level(k,job->kind);
            if((job->kind==2 && value>=97) ||
               (job->kind==1 && bf_capacity[k]>0 && value>bf_capacity[k]*.60f))return -7;
        }
    }else if(f-g_give[i].at<=23 && r>10.f)return -8;
    if((r<=4.5f && g_give[i].walking) || (!g_give[i].walking && f-g_give[i].at==23)){
        if(fabsf(p[1]-q[1])>1.65f)return -9;
        if(!bf_handoff(p,q))return -10;
    }
    return 1;
}
static void bf_end_give(int i){
    BotDrive *d=DRIVE(i);
    if(!g_give[i].walking && g_inject[i].n &&
       (g_inject[i].hash[0]==IN_QUICK_GADGET1 || g_inject[i].hash[0]==IN_THROW_GADGET2)){
        g_inject[i].n=0;
    }
    g_giveOn[i]=0;
    if(!d->manual && !d->enemy){d->aimOn=0;d->aimAt[0]=0;if(d->mode==2)d->mode=0;}
}
static int bf_rendezvous(int i,const float *p){
    char *pl=H->bots[i],*so=player_soldier(pl);BotDrive *d=DRIVE(i);
    unsigned f=H->frame;
    if(!so || bf_patient[i]!=so || d->manual || d->enemy || g_giveOn[i] ||
       g_boardUntil[i] || g_inCover[i] || g_gliding[i] || (g_hitAt[i] && f-g_hitAt[i]<95))return 0;
    int kind=bf_need[i][0] && f-bf_need[i][0]<470 && soldier_health(so)<77?2:
        bf_need[i][1] && f-bf_need[i][1]<470?1:0;
    if(!kind)return 0;
    int team=player_team(pl);float best=32,point[3];int found=0;
    for(int j=0;j<H->botCount;j++){
        if(j==i)continue;
        int assigned=g_giveOn[j] && bf_jobs[j].client==pl && bf_jobs[j].kind==kind;
        if(!assigned && (g_giveOn[j] || (BOT_CLASS(j)&3)!=(kind==2?0:2)))continue;
        char *other=H->bots[j],*body=player_soldier(other);float q[3];
        if(!body || player_team(other)!=team || player_vehicle(other) ||
           !safe_read(body+OFF_SOLDIER_POS,q,12) || fabsf(p[1]-q[1])>2.8f)continue;
        float r=hypotf(q[0]-p[0],q[2]-p[2]);
        if(!assigned && (r>=best || !gear_entry(other,kClassGear[kind==2?0:2][0])))continue;
        memcpy(point,q,12);found=1;best=r;
        if(assigned)break;
    }
    if(!found || best>43)return 0;
    g_hold[i]=0;d->on=1;
    if(best<4.f){d->mode=0;d->fwd=d->turn=d->strafe=d->sprint=0;return 1;}
    d->mode=3;d->tx=point[0];d->tz=point[2];g_driveTy[i]=NAN;
    return 1;
}
