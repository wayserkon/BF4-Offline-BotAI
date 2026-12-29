/* Keep steering with the normal route follower. Use a fresh waypoint for
   smoke alignment, otherwise only look a few metres along the current run. */
static int bf_screen_leg(int i,const BotDrive *d,const float *p,float *leg){
    if(g_pathN[i]>0 && g_pathN[i]<=BOT_PATH_MAX && g_pathK[i]>=0 &&
       g_pathK[i]<g_pathN[i] && g_pathAt[i] && H->frame-g_pathAt[i]<=150){
        const float *q=g_path[i]+3*g_pathK[i];
        if(sane_pos(q)){
            memcpy(leg,q,12);return 1;
        }
    }
    float x=d->tx-p[0],z=d->tz-p[2],t=8/fmaxf(8,hypotf(x,z));
    leg[0]=p[0]+x*t;leg[1]=p[1];leg[2]=p[2]+z*t;
    return 0;
}

/* Front-line smoke does not require an opponent in direct view. Look for
   pressure on this route, not simply a deficit across the whole map. */
static int bf_relay(int i,const float *p,int allies,int pressure,float risk,float *q){
    BotDrive *d=DRIVE(i);BPTeam *s=bp_team+i;
    if(!g_brain || d->mode!=3 || d->manual || d->enemy || d->nact || g_hold[i] ||
       g_inCover[i] || g_boardUntil[i] || g_repVeh[i] || g_reviving[i] ||
       g_giveOn[i] || g_placeAt[i] || g_nadeAt[i] || bf_exiting(i) ||
       d->fwd<.8f || !allies || soldier_health(s->body)<50)return 0;
    float leg[3];
    if(!bf_screen_leg(i,d,p,leg))return 0;
    if(bp_metres(p,leg)<11 && !bf_walk_leg(p,g_path[i]+3*g_pathK[i],g_pathN[i]-g_pathK[i],leg))
        return 0;
    BFScreen scan=bf_screen_scan(bf_zones,16,H->frame,s->team,p,leg);
    int push=bpa_pushing(i);
    if(!pressure && !push && !scan.cloud && risk<.34f)return 0;
    float urge=bp_siege_push(i);
    if(!scan.cloud && !push && !(urge>.15f) && risk<.34f)return 0;
    if(!bf_relay_aim(p,leg,&scan,q) || bf_near_cloud(s->team,q) || bf_screen_reserved(s->team,q))return 0;
    unsigned roll=bf_mix((H->frame/120)*313u+(i+1)*2099u)%100;
    if(roll>=22+54*bf_unit(urge)+12*push+14*(scan.cloud!=NULL)+28*risk)return 0;
    return scan.cloud?5:4;
}

/* Count actual entry and movement separately from a sprint command. Sample
   only a living infantryman of the same team and life, never a new spawn. */
typedef struct {
    char *body;
    unsigned at,cloud;
    int team,inside,source;
    float p[3],x,z;
} BFScreenRun;
static BFScreenRun bf_runs[MAX_BOTS];
static void bf_run_review(int i,BPTeam *s){
    BFScreenRun *r=bf_runs+i;
    if(!r->at)return;
    unsigned age=H->frame-r->at;
    if(age>120 || !s->mobile || r->team!=s->team || r->body!=s->body ||
       player_soldier(H->bots[i])!=r->body || player_vehicle(H->bots[i])){
        r->at=0;return;
    }
    const BFArea *a=bf_zones+r->source;
    if(!r->inside && a->start==r->cloud && H->frame<a->end &&
       fabsf(s->position[1]-a->p[1])<2.3f && bp_metres(s->position,a->p)<5.7f)r->inside=1;
    if(age<105)return;
    float gain=(s->position[0]-r->p[0])*r->x+(s->position[2]-r->p[2])*r->z;
    if(bp_metres(r->p,s->position)<20 && fabsf(r->p[1]-s->position[1])<3)
        bot_log("screen: followup b=%d team=%d entered=%d forward=%.2f",i,r->team,r->inside,gain);
    r->at=0;
}
static void bf_run_start(int i,BPTeam *s,const BFScreen *scan,const float *leg,float push,int changed){
    BFScreenRun *r=bf_runs+i;
    if(r->at || (r->cloud==scan->cloud->start && r->body==s->body && r->team==s->team))return;
    float x=leg[0]-s->position[0],z=leg[2]-s->position[2],len=hypotf(x,z);
    if(!(len>1))return;
    *r=(BFScreenRun){.body=s->body,.at=H->frame,.cloud=scan->cloud->start,
        .team=s->team,.inside=scan->inside,.source=(int)(scan->cloud-bf_zones),.x=x/len,.z=z/len};
    memcpy(r->p,s->position,12);
    bot_log("screen: run b=%d team=%d friendly=%d inside=%d push=%.2f changed=%d frame=%u cloud=%u",i,
            s->team,s->team==scan->cloud->team,scan->inside,push,changed,H->frame,r->cloud);
}
