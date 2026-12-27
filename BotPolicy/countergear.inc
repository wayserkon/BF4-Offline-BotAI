/* Observe the same snapshot as vreg_tick, without admitting equipment
   to the vehicle registry. No additional scans or entity writes. */
#include "countergear.h"

typedef struct { char *life; unsigned start; int kind,act,team,before,squad; } BPCGPending;
typedef struct { char *object; int kind; float p[3]; } BPCGObject;
typedef struct {
    BPCGObject object;
    unsigned lock,shots,serial;
    int squad;
} BPCGTrack;
typedef struct {
    char *life;
    unsigned key,until,retry,shot;
    int index,before;
    float hp;
} BPCGAim;
#define BPCG_CAP (MAX_BOTS*3)
static BPCGPending bpcg_pending[MAX_BOTS];
static BPCGDrop bpcg_drops[BPCG_CAP];
static BPCGTrack bpcg_tracks[BPCG_CAP];
static BPCGAim bpcg_aim[MAX_BOTS];
static BPCGObject bpcg_last[VREG_MAX];
static int bpcg_last_n,bpcg_live;
static const char *const bpcg_name[]={"unknown","TUGS","claymore","beacon"};
/* Counts are candidate checks between snapshots, not unique bots or hits. */
typedef struct { unsigned fov,fog,gear,wall,friendLine,aim,barrel,hp; } BPCGChecks;
static BPCGChecks bpcg_checks;

static int bpcg_entity(char *v,BPCGObject *out){
    if(!v || rd64(v)!=(uint64_t)EXE(VT_VEHICLE))return 0;
    char *data=(char *)rd64(v+0x30);
    if(!data)return 0;
    /* Same asset/name fields as upstream vehicle_valid and vscan_worker. */
    char name[80]={0};int kind=0;
    for(int j=0;j<2 && !kind;j++){
        char *s=(char *)rd64(data+(j?0x248:0x130));
        if(s && safe_read(s,name,sizeof name-1))kind=bpcg_type(name);
    }
    if(!kind || !vehicle_pos(v,out->p) || !sane_pos(out->p))return 0;
    out->object=v;out->kind=kind;return 1;
}
static int bpcg_same(const BPCGObject *a,const BPCGObject *b){
    return a->object==b->object && a->kind==b->kind && bp_metres(a->p,b->p)<.4f;
}
static int bpcg_current(BPCGTrack *t){
    BPCGObject live;
    return t->object.object && bpcg_entity(t->object.object,&live) && bpcg_same(&live,&t->object);
}
/* A friendly landmark, never a spawn handle. Match the placement-time
   squad, inventory debit, unique scan and still-live entity together. */
static int bpcg_friendly_radio(int team,int sq,const float *p,float radius){
    if(!bpcg_live || !bp_active || !g_nav || g_navBuilding || is_rush_mode() ||
       team<1 || team>2 || sq<1 || sq>32 || !p || !sane_pos(p))return 0;
    for(int k=BPCG_BEACON-1;k<BPCG_CAP;k+=3){
        BPCGDrop *a=bpcg_drops+k;BPCGTrack *t=bpcg_tracks+k;
        if(a->team!=team || a->kind!=BPCG_BEACON || t->squad!=sq || !a->lastSeen ||
           t->serial!=g_nav->serial ||
           !bpcg_fresh(a,H->frame) || !t->object.object ||
           fabsf(p[1]-t->object.p[1])>2.4f || bp_metres(p,t->object.p)>radius)continue;
        if(bpcg_owner(bpcg_drops,BPCG_CAP,BPCG_BEACON,t->object.p,H->frame)==k &&
           bpcg_current(t))return 1;
    }
    return 0;
}
static int bp_live_beacon(int team,int sq,const float *p){
    return bpcg_friendly_radio(team,sq,p,18.f);
}
static void bpcg_scan(int n){
    if(!bp_active || !g_nav || g_navBuilding || is_rush_mode() || n<0 || n>VREG_MAX)return;
    BPCGObject objects[VREG_MAX];int count=0,linked=0,beacons=0;
    for(int k=0;k<n;k++)if(bpcg_entity(g_vscanOut[k],objects+count)){
        beacons+=objects[count].kind==BPCG_BEACON;count++;
    }
    for(int k=0;k<count;k++){
        BPCGObject *o=objects+k;
        int stale=0;
        for(int j=0;j<bpcg_last_n;j++)if(bpcg_same(o,bpcg_last+j)){stale=1;break;}
        int ix=bpcg_owner(bpcg_drops,BPCG_CAP,o->kind,o->p,H->frame);
        if(ix<0)continue;
        BPCGDrop *a=bpcg_drops+ix;BPCGTrack *t=bpcg_tracks+ix;
        int ambiguous=0;
        for(int j=0;j<count;j++)if(j!=k && bpcg_match(a,objects[j].kind,objects[j].p,H->frame))ambiguous=1;
        if(ambiguous){
            a->at=0;*t=(BPCGTrack){0};
            continue;
        }
        if(t->object.object){
            if(bpcg_same(o,&t->object))a->lastSeen=H->frame;
            continue;
        }
        if(stale)continue; /* Never transfer a new placement to a pre-existing entity. */
        t->object=*o;a->lastSeen=H->frame;linked++;
        bot_log("countergear: link drop=%u owner=%d team=%d kind=%s dist=%.2f age=%u",
                a->at,ix/3,a->team,bpcg_name[a->kind],bp_metres(a->p,o->p),H->frame-a->at);
    }
    bpcg_last_n=count;memcpy(bpcg_last,objects,count*sizeof *objects);
    bot_log("countergear: scan candidates=%d beacon=%d TUGS=%d linked=%d",n,beacons,count-beacons,linked);
    BPCGChecks c=bpcg_checks;
    bot_log("countergear: checks inView=%u smoke=%u weapon=%u blocked=%u friend=%u turning=%u barrel=%u hp=%u",
            c.fov,c.fog,c.gear,c.wall,c.friendLine,c.aim,c.barrel,c.hp);
    bpcg_checks=(BPCGChecks){0};
}
static void bpcg_place(int i,char *so,int kind,int act,int team){
    if(!bp_active || is_rush_mode() || (team!=1 && team!=2) || !so ||
       kind<1 || kind>3 || (act!=13 && act!=14))return;
    int stock=bf_gadget_count(H->bots[i],act);
    if(stock>0)bpcg_pending[i]=(BPCGPending){so,H->frame,kind,act,team,stock,
                                              kind==BPCG_BEACON?bps_nodes[i].sq:0};
}
static void bpcg_observe(int i){
    BPCGPending *b=bpcg_pending+i;unsigned f=H->frame;
    if(!b->start || f-b->start<50 || (f+i)%3)return;
    char *pl=H->bots[i];
    if(f-b->start>99 || b->life!=player_soldier(pl) || player_team(pl)!=b->team ||
       g_placeAt[i]!=b->start){b->start=0;return;}
    int left=bf_gadget_count(pl,b->act);
    if(left<0 || left>=b->before)return;
    b->start=0;
    int ix=i*3+b->kind-1;
    BPCGDrop a={.kind=b->kind,.team=b->team,.at=f};
    if(!safe_read(b->life+OFF_SOLDIER_POS,a.p,12) || !sane_pos(a.p))return;
    bpcg_tracks[ix]=(BPCGTrack){.squad=b->squad,.serial=g_nav->serial};bpcg_drops[ix]=a;
    bot_log("countergear: debit drop=%u owner=%d team=%d kind=%s before=%d left=%d",f,i,
            b->team,bpcg_name[b->kind],b->before,left);
}
static void bpcg_tick(void){
    unsigned f=H->frame;
    static unsigned serial,last;
    if(!g_nav || g_navBuilding || serial!=g_nav->serial || last>f || !bp_active){
        if(last){
            bpcg_live=bpcg_last_n=0;
            bpcg_checks=(BPCGChecks){0};
            memset(bpcg_pending,0,sizeof bpcg_pending);
            memset(bpcg_drops,0,sizeof bpcg_drops);
            memset(bpcg_tracks,0,sizeof bpcg_tracks);
            memset(bpcg_aim,0,sizeof bpcg_aim);
        }
        serial=g_nav?g_nav->serial:0;last=0;
    }
    if(!bp_active || !g_nav || g_navBuilding || is_rush_mode())return;
    last=f;
    for(int i=0;i<H->botCount;i++){
        BPSBeacon *b=bps_nodes+i;
        if(b->waiting && b->at==f)bpcg_place(i,b->life,BPCG_BEACON,b->action,b->team);
        bpcg_observe(i);
        BPCGAim *u=bpcg_aim+i;
        if(!u->shot || f-u->shot<32)continue;
        int mag,res,spent=-1;
        if(u->life==player_soldier(H->bots[i]) && bf_primary(H->bots[i],&mag,&res) &&
           mag<=u->before)spent=u->before-mag;
        BPCGTrack *t=bpcg_tracks+u->index;
        int same=bpcg_drops[u->index].at==u->key && bpcg_current(t);
        float hp=same?vehicle_health_frac(t->object.object):-1.f;
        /* A disappearance can be replacement, a map change or another shooter's work. */
        bot_log("countergear: review b=%d drop=%u owner=%d spent=%d same=%d hpBefore=%.2f hpNow=%.2f",
            i,u->key,u->index/3,spent,same,u->hp,hp);
        u->shot=0;
    }
    bpcg_live=0;
    for(int k=0;k<BPCG_CAP;k++){
        BPCGDrop *a=bpcg_drops+k;BPCGTrack *t=bpcg_tracks+k;
        if(!a->at)continue;
        int mine=a->kind==BPCG_CLAYMORE;
        if(!bpcg_fresh(a,f) || (t->object.object && !((f+k)%15) && !bpcg_current(t))){
            if(t->object.object)bot_log("countergear: expired drop=%u owner=%d age=%u bursts=%u",
                a->at,k/3,f-a->at,t->shots);
            a->at=0;*t=(BPCGTrack){0};
        }else if(mine || t->object.object)bpcg_live++;
    }
}

/* A recent claymore placement is only a cue. Sidestep a visible risk
   if the floor is connected. Never shoot an estimated explosive position. */
static int bpcg_avoid(BotDrive *d,const float *p,float yaw,float error){
    if(d->fwd<.5f || fabsf(d->strafe)>.25f || fabsf(error)>.48f)return 0;
    float side=error>0?-1.f:1.f;
    float q[]={p[0]+2.2f*side*cosf(yaw)+sinf(yaw),p[1],p[2]-2.2f*side*sinf(yaw)+cosf(yaw)};
    float floor[3];
    if(!nav_snap(g_nav,q[0],q[1],q[2],floor) || bp_metres(q,floor)>.85f ||
       !bf_floor_link(p,q) || !bf_floor_link(p,floor))return 0;
    d->strafe=side;d->fwd=.42f;d->sprint=0;
    return 1;
}
static int bpcg_drive(int i,BotDrive *d){
    unsigned f=H->frame;BPCGAim *u=bpcg_aim+i;
    if(!bpcg_live || !bp_active || !g_brain || !g_nav || g_navBuilding || is_rush_mode() ||
       (u->until<=f && ((f+5*i)%13 || f<u->retry || u->shot)))return 0;
    if(d->manual || d->enemy || d->nact || d->pistol || d->mode!=3 || g_inject[i].n ||
       g_inCover[i] || g_giveOn[i] || g_placeAt[i] || g_reviving[i] || g_rocketVeh[i] ||
       g_boardUntil[i] || g_nadeAt[i] || g_gliding[i] || g_hideVeh[i] || g_repVeh[i] ||
       g_passive[i] || f<d->reloadUntil || f<d->sideUntil || f<d->vaultUntil ||
       f<d->jumpUntil || f<d->backUntil || bf_exiting(i) || f<bf_info[i].expire ||
       f-g_fightSoldierAt[i]<120 || bp_since_hit(i)<42){u->until=0;return 0;}
    char *pl=H->bots[i],*so=player_soldier(pl);int team=player_team(pl);
    float p[3],yaw,pitch;
    if(!so || player_vehicle(pl) || !safe_read(so+OFF_SOLDIER_POS,p,12) || !sane_pos(p) ||
       !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !safe_read(so+OFF_SOLDIER_PITCH,&pitch,4) ||
       !isfinite(yaw+pitch))return 0;
    float eye[]={p[0],p[1]+bf_eye_height(so),p[2]};
    int active=u->until>f,first=active?u->index:0,end=active?first+1:BPCG_CAP;
    for(int k=first;k<end;k++){
        BPCGDrop *a=bpcg_drops+k;BPCGTrack *t=bpcg_tracks+k;
        if(!a->at || a->team==team || (active && (a->at!=u->key || u->life!=so)))continue;
        int mine=a->kind==BPCG_CLAYMORE;
        if(!mine && (!t->object.object || (!active && (f<t->lock || t->shots>=3))))continue;
        const float *target=mine?a->p:t->object.p;
        float x=target[0]-p[0],z=target[2]-p[2],r=hypotf(x,z);
        float err=bp_angle(atan2f(x,z)-yaw);
        if(!bpcg_visible(team,a,p,r,err))continue;
        float q[]={target[0],target[1]+(mine?.10f:.19f),target[2]};
        if(!mine)bpcg_checks.fov++;
        if(bf_smoked(eye,q)){if(!mine)bpcg_checks.fog++;continue;}
        if(mine){
            if(bf_line_open(eye,q) && bpcg_avoid(d,p,yaw,err)){
                if(!active){
                    *u=(BPCGAim){.life=so,.key=a->at,.index=k,.until=f+21,.retry=f+102};
                    bot_log("countergear: avoid b=%d drop=%u owner=%d range=%.1f",i,a->at,k/3,r);
                }
                return 0;
            }
            continue;
        }
        if(!bpcg_current(t) || bpcg_owner(bpcg_drops,BPCG_CAP,a->kind,target,f)!=k)continue;
        int mag,res,held,spare;
        if(!bf_primary(pl,&mag,&res) || mag<3 || !player_ammo(pl,&held,&spare) ||
           held!=mag || spare!=res){bpcg_checks.gear++;continue;}
        /* Stop the test ray at the near face of the gadget itself. A
           second full-length ray above it checks for intervening walls. */
        float face[]={q[0]-.18f*x/r,q[1]+.18f*(eye[1]-q[1])/r,q[2]-.18f*z/r};
        float top[]={q[0],q[1]+.42f,q[2]};
        if(!bf_line_open(eye,face) || !bf_line_open(eye,top)){bpcg_checks.wall++;continue;}
        float pe=PITCH_UP*atan2f(q[1]-eye[1],r)-pitch;
        int aligned=bpcg_aligned(a->kind,r,err,pe);
        float lane[3];
        if(aligned){
            lane[0]=eye[0]+r*sinf(yaw);lane[1]=eye[1]+r*tanf(pitch*PITCH_UP);
            lane[2]=eye[2]+r*cosf(yaw);
        }
        if((!active || aligned) && bf_friend(i,eye,aligned?lane:q,!active && aligned?q:NULL,team)){
            bpcg_checks.friendLine++;
            if(!active)continue;
            u->until=0;return 0;
        }
        if(!active){
            *u=(BPCGAim){.life=so,.key=a->at,.index=k,.until=f+49,.retry=f+150};
            t->lock=f+68;
            bot_log("countergear: sight b=%d team=%d drop=%u owner=%d kind=%s range=%.1f",
                    i,team,a->at,k/3,bpcg_name[a->kind],r);
        }
        d->turn=TURN_SIGN*fminf(.88f,fmaxf(-.88f,err*2.25f));
        g_pitchCmd[i]=PITCH_SIGN*fminf(.78f,fmaxf(-.78f,pe*1.75f));g_pitchCmdOn[i]=1;
        d->sprint=0;d->fwd=fminf(d->fwd,.46f);
        if(!aligned){bpcg_checks.aim++;return 0;}
        if(!bf_barrel(eye,yaw,pitch,r-.18f)){bpcg_checks.barrel++;u->until=0;return 0;}
        if(!u->shot){
            u->hp=vehicle_health_frac(t->object.object);
            if(!(u->hp>0)){bpcg_checks.hp++;u->until=0;return 0;}
            u->before=mag;u->shot=f;u->until=f+17;
            t->shots++;t->lock=f+108;
            bot_log("countergear: trigger b=%d drop=%u owner=%d kind=%s burst=%u range=%.1f",
                     i,a->at,k/3,bpcg_name[a->kind],t->shots,r);
        }
        return 1;
    }
    u->until=0;
    return 0;
}
