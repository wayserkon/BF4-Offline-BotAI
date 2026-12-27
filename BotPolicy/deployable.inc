#include "deployable.h"
/* Same input sequence as gadget_tick. The original path remains in charge
   in Rush, without navigation, and for kits which we do not handle. */
static const char *const bpd_key[BPD_TYPES]={ "/u_ugs","/u_claymore","/u_m15","/u_mp_aps" };
static const int bpd_type[BPD_TYPES]={ BPD_SENSOR,BPD_CLAY,BPD_MINE,BPD_APS };
static const char *const bpd_name[BPD_TYPES]={ "TUGS","claymore","M15","MP-APS" };
typedef struct { unsigned until;float p[3]; } BPDLease;
typedef struct {
    char *life;
    int team,index,action,before,pending,veto,held,pressed,used[BPD_TYPES];
    unsigned start,next;
    float p[3];
    BPDLease leases[BPD_TYPES][2];
} BPDUnit;
static BPDUnit bpd_units[MAX_BOTS];
enum { BPD_CANCELLED=4 };
static int bpd_enabled(void){
    return bp_active && g_nav && !g_navBuilding && !is_rush_mode();
}
static int bpd_managed(int i){
    if(!bpd_enabled())return 0;
    char *pl=H->bots[i];
    for(int j=0;pl && j<BPD_TYPES;j++)if(kit_gadget_action(pl,bpd_key[j]))return 1;
    return 0;
}
static int bpd_taken(int team,int ix,const float *p){
    unsigned f=H->frame;
    for(int i=0;i<H->botCount;i++){
        BPDUnit *u=bpd_units+i;
        if(u->team!=team)continue;
        if(u->pending && u->index==ix && bpd_duplicate(bpd_type[ix],p,u->p))return 1;
        for(int j=0;j<2;j++){
            BPDLease *l=&u->leases[ix][j];
            if(l->until>f && bpd_duplicate(bpd_type[ix],p,l->p))return 1;
        }
    }
    return 0;
}
static void bpd_review(int i,BPDUnit *u){
    unsigned f=H->frame;
    if(!u->pending || f-u->start<101)return;
    int j=u->index,spent=0;
    if(bpd_type[j]==BPD_MINE || bpd_type[j]==BPD_APS){
        int left=bf_gadget_count(H->bots[i],u->action);
        spent=left>=0 && left<u->before && g_placeAt[i]==u->start &&
            kit_gadget_action(H->bots[i],bpd_key[j])==u->action;
    }else{
        /* The countergear observer is the sole source of these two debits.
           A debit itself establishes neither an entity nor its effect. */
        BPCGDrop *a=&bpcg_drops[i*3+bpd_type[j]-1];
        spent=a->kind==bpd_type[j] && a->team==u->team &&
              a->at-u->start>=50 && a->at-u->start<=99;
    }
    u->pending=0;
    if(spent){
        bf_spent_gear(i,u->life,u->action==13?2:5);
        BPDLease *l=&u->leases[j][u->used[j]%2];
        l->until=f+(j?2100:2400);memcpy(l->p,u->p,12);
        u->used[j]++;u->next=f+(j?590:1500);
    }else u->next=f+317;
    bot_log("deployable: review b=%d team=%d kind=%s start=%u debit=%d veto=%d held=%d pressed=%d",
            i,u->team,bpd_name[j],u->start,spent,u->veto,u->held,u->pressed);
}
static int bpd_road_here(const float *p){
    float q[3];
    return g_driveMask && nav_mask_nearest(g_nav,g_driveMask,p[0],p[2],3.f,q) && bpd_road(p,q);
}
/* Keep a true ally blocking the drop, even on a server without FF. */
static int bpd_space(int i,int kind,const float *p,float yaw){
    int team=bp_team[i].team;
    float x=p[0]+sinf(yaw),z=p[2]+cosf(yaw);
    float r=(kind==BPD_SENSOR || kind==BPD_APS || bp_ff_off()==1)?.75f:kind==BPD_CLAY?4.5f:6.f;
    for(int j=0;j<bp_walk_count;j++){
        BPWalker *w=bp_walk+j;
        if(w->team!=team || w->who==H->bots[i] || fabsf(p[1]-w->pos[1])>1.6f)continue;
        if(hypotf(w->pos[0]-x,w->pos[2]-z)<r)return 0;
    }
    if(kind==BPD_CLAY || kind==BPD_APS){
        float a[]={x,p[1]+.45f,z},b[]={x+2.4f*sinf(yaw),a[1],z+2.4f*cosf(yaw)};
        if(!bf_line_open(a,b))return 0;
    }
    return kind!=BPD_MINE || bpd_road_here((float[]){x,p[1],z});
}
/* Only constrain our own active placement, never someone else's manual
   input. Stop holding fire once the gadget inventory has changed. */
static int bpd_release(int i,char *so){
    BPDUnit *u=bpd_units+i;BotDrive *d=DRIVE(i);
    if(!u->pending || g_placeAt[i]!=u->start)return 1;
    char *pl=H->bots[i];int j=u->index;
    if(u->veto)return 0;
    int ok=bpd_enabled() && so && so==u->life && player_team(pl)==u->team &&
       !d->manual && !d->enemy && !player_vehicle(pl) && !g_giveOn[i] &&
       !g_reviving[i] && !g_gliding[i] && !g_boardUntil[i] && bp_since_hit(i)>=90 &&
       kit_gadget_action(pl,bpd_key[j])==u->action;
    int left=ok?bf_gadget_count(pl,u->action):-1;
    unsigned age=H->frame-u->start;
    if(ok && left>=u->before && (age-50)%4==0){
        /* A known rifle, pistol or wrong gadget cannot stand in for the
           requested item. A late switch may still complete before t=70.
           Keep the last positive observation across owner-only samples. */
        int mag,reserve,slot=-1;
        if(bc_ammo(pl,&mag,&reserve,&slot) && slot>=0)u->held=slot;
    }
    if(ok && left>=u->before && u->held>=0 && u->held!=(u->action==13?2:5)){
        if(u->pressed && d->nact==1 && d->act[0]==ACT_FIRE)d->nact=0;
        if(age>=66)u->veto=3;
        return 0;
    }
    if(ok && left>=u->before && (!u->pressed || age==58 || age==66)){
        float p[3],yaw;
        ok=safe_read(so+OFF_SOLDIER_POS,p,12) && bp_metres(p,u->p)<=1.35f &&
           safe_read(so+OFF_SOLDIER_YAW,&yaw,4) && isfinite(yaw) && bf_site(i,p) &&
           bps_clear_drop(so,p) && bpd_space(i,bpd_type[j],p,yaw);
    }
    if(ok && left>=u->before){u->pressed=1;return 1;}
    u->veto=(!ok || left<0)?1:2;
    if(!d->manual && d->nact==1 && d->act[0]==ACT_FIRE)d->nact=0;
    return 0;
}
static void bpd_contact(BPDScene *s,const float *p,const float *q,int armor,float *best,const float **face){
    if(fabsf(p[1]-q[1])>(armor?5.f:3.f))return;
    float d=bp_metres(p,q);
    if(d<13)s->urgent=1;
    if(armor){
        if(d<82){
            if(!s->armor || d<*best){*best=d;*face=q;}
            s->armor=1;
        }
        return;
    }
    if(d<42){
        s->contact=1;
        if(d<*best){*best=d;*face=q;}
    }
}
static int bpd_scene(int i,const float *p,float yaw,BPDScene *s){
    BPTeam *self=bp_team+i;int t=self->team,q=self->squad;
    unsigned f=H->frame;
    int flag=bp_sector(p,60.f),raid=bp_raid_goal(i);
    const float *face=NULL;float best=43;
    *s=(BPDScene){.range=99,.drive=bp_raid_drive(i),.push=bp_siege_push(i)};
    if(flag>=0){
        BPFlag *a=bp_flags+flag;
        if(fabsf(a->pos[1]-p[1])<8){
            face=a->pos;s->range=bp_metres(p,face);
            s->alert=a->state[t]==BP_CONTEST || a->state[t]==BP_LOSING || a->state[t]==BP_TAKING;
            s->ordered=flag==raid || flag==bp_strategy_goal(t,q);
        }
    }
    /* Reports and still-valid friendly spots only, not enemy transforms. */
    for(int j=0;j<bp_mark_count;j++){
        BPMarker *m=bp_marks+j;
        if(m->team==t && m->until>f && f-m->recorded<=150)
            bpd_contact(s,p,m->pos,m->armor,&best,&face);
    }
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(m->team!=t)continue;
        if(m->reported && f-m->reported<180)bpd_contact(s,p,m->contact,0,&best,&face);
        if(j==i || !m->mobile || fabsf(m->position[1]-p[1])>2.4f)continue;
        float d=bp_metres(p,m->position);
        if(d<5)s->crowd++;
        if(d<14){
            s->nearby++;
            if(bp_since_hit(j)<145 || DRIVE(j)->enemy)s->underFire=1;
        }
        if(q && m->squad==q && d<27)s->squad=1;
    }
#ifdef BP_ROUTE_FIELD
    BPRWalk *w=bpr_walk+i;BPRTransit *r=bpr_transit+i;
    s->lane=(w->body==self->body && w->active && f-w->active<60 && w->lane>=0) ||
            (r->body==self->body && r->at && f-r->at<20 && !r->passed && r->lane>=0);
#endif
    if(s->urgent || (!face && !s->lane && !s->armor))return 0;
    if(raid>=0 && s->drive>0 && !s->contact && !s->alert &&
       bf_gadget_count(H->bots[i],kit_gadget_action(H->bots[i],"beacon"))>0 &&
       !(bps_nodes[i].life==self->body && bps_nodes[i].until>f))s->radio=1;
    if(s->radio || !bf_site(i,p) || nav_is_water(g_nav,p[0],p[1],p[2]) ||
       !bps_clear_drop(self->body,p))return 0;
    float a[]={p[0],p[1]+.75f,p[2]};
    if(face){
        float x=face[0]-p[0],z=face[2]-p[2];
        s->facing=(sinf(yaw)*x+cosf(yaw)*z)/fmaxf(.01f,hypotf(x,z));
        float b[]={face[0],face[1]+1.f,face[2]};
        s->shield=!bf_line_open(a,b);
    }
    for(int k=0;k<4;k++){
        float step=k&1?2.85f:-2.85f;
        float b[]={p[0]+(k<2?step:0),a[1],p[2]+(k>=2?step:0)};
        s->walls+=!bf_line_open(a,b);
    }
    return 1;
}
/* gadget_tick can still issue fire on frames 50..69 after the policy or
   the nav graph goes away. Preserve the veto for that exact operation
   while discarding its scene and leases. Leave the fallback draw intact. */
static void bpd_reset(unsigned f){
    for(int i=0;i<MAX_BOTS;i++){
        BPDUnit *u=bpd_units+i;
        if(i<H->botCount && u->pending && u->life==g_gadgetSoldier[i] &&
           g_placeAt[i]==u->start && f-u->start<70){
            BotDrive *d=DRIVE(i);
            if(!u->veto && u->pressed && !d->manual && d->nact==1 && d->act[0]==ACT_FIRE)
                d->nact=0;
            *u=(BPDUnit){.life=u->life,.start=u->start,.pending=1,.veto=BPD_CANCELLED};
        }else *u=(BPDUnit){0};
    }
}
static void bpd_tick(void){
    static unsigned serial,last;
    unsigned f=H->frame;
    int enabled=bpd_enabled();
    if(!enabled || g_nav->serial!=serial || last>f){
        if(last)bpd_reset(f);
        last=0;serial=g_nav?g_nav->serial:0;
    }
    if(!enabled)return;
    last=f;
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;BPDUnit *u=bpd_units+i;
        char *pl=H->bots[i],*so=g_gadgetSoldier[i];BotDrive *d=DRIVE(i);
        if(u->veto==BPD_CANCELLED){
            if(u->life==so && g_placeAt[i]==u->start && f-u->start<70)continue;
            *u=(BPDUnit){0};
        }
        if(u->life!=so || s->team!=u->team){
            if(u->pending && u->life==so && g_placeAt[i]==u->start && f-u->start<101){
                u->veto=1;
                if(!d->manual && u->pressed && d->nact==1 && d->act[0]==ACT_FIRE)d->nact=0;
                continue;
            }
            if(u->pending)bot_log("deployable: interrupted b=%d team=%d kind=%s start=%u",
                                  i,u->team,bpd_name[u->index],u->start);
            *u=(BPDUnit){.life=so,.team=s->team};
        }
        if(!so || !pl || s->team<1 || s->team>2)continue;
        if(u->pending)bpd_review(i,u);
        if((f+i)%45 || !s->mobile || s->body!=so || u->pending || f<u->next ||
           g_placeAt[i] || bps_nodes[i].waiting || f-g_fightSoldierAt[i]<240 ||
           d->mode!=3 || d->enemy || d->manual || g_nadeAt[i] || g_prone[i] ||
           g_rocketVeh[i] || g_repVeh[i] || g_passive[i] || g_hold[i] || g_ssK>=0 || g_climbUntil[i] ||
           bf_exiting(i) || f<d->sideUntil || f<d->backUntil || !bf_giver(i) ||
           so!=player_soldier(pl) || player_team(pl)!=s->team)continue;
        int act[BPD_TYPES]={0},stock[BPD_TYPES]={0},available=0;
        for(int j=0;j<BPD_TYPES;j++){
            if(j && u->used[j]>=2)continue;
            act[j]=kit_gadget_action(pl,bpd_key[j]);
            stock[j]=bf_gadget_count(pl,act[j]);
            if(bpd_slot(act[j],stock[j]))available=1;
        }
        if(!available)continue;
        float p[3],yaw;BPDScene scene;
        if(!safe_read(so+OFF_SOLDIER_POS,p,12) || !sane_pos(p) ||
           !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw) ||
           !bpd_scene(i,p,yaw,&scene))continue;
        /* A stable draw per patch, not a new lottery on every tick. */
        unsigned patch=(unsigned)(int)floorf(p[0]/7)*3079u+(unsigned)(int)floorf(p[2]/7)*3919u+
                       (unsigned)(int)floorf(p[1]/3)*2111u+i*709u+f/480;
        int pick=-1;float best=0,chance=0;
        for(int j=0;j<BPD_TYPES;j++){
            int kind=bpd_type[j];
            if(!bpd_slot(act[j],stock[j]) || bpd_taken(s->team,j,p) || !bpd_space(i,kind,p,yaw))continue;
            if(kind==BPD_MINE)scene.road=1;
            float prob=bpd_chance(kind,&scene),roll=(bf_mix(patch+j*227u)>>8)/16777216.f;
            if(prob-roll>best){best=prob-roll;pick=j;chance=prob;}
        }
        if(pick<0)continue;
        int action=act[pick],kind=bpd_type[pick];
        u->start=f;u->index=pick;u->action=action;u->before=stock[pick];
        u->pending=1;u->veto=0;u->pressed=0;u->held=-1;memcpy(u->p,p,12);
        if(kind==BPD_SENSOR || kind==BPD_CLAY)bpcg_place(i,so,kind,action,u->team);
        g_placeAt[i]=f;bps_brace[i]=f+72;
        g_placeHash[i]=action==14?0x33ebbc17u:0x33ebbc16u;
        g_inject[i].hash[0]=g_placeHash[i];g_inject[i].val[0]=1;g_inject[i].n=1;d->swapAt=f;
        bot_log("deployable: attempt b=%d team=%d kind=%s start=%u stock=%d range=%.1f lane=%d contact=%d armor=%d shield=%d walls=%d drive=%.2f chance=%.2f",
            i,u->team,bpd_name[pick],f,u->before,scene.range,scene.lane,scene.contact,scene.armor,
            scene.shield,scene.walls,scene.drive,chance);
    }
}
