#include "medic.h"
static int can_see(const float *, const float *, float);
static unsigned g_hitAt[MAX_BOTS];
typedef struct {unsigned style,jump;float start[3],danger[3];int known;} BPRescue;
static BPRescue bp_rescue[MAX_BOTS];
static unsigned bp_screening[MAX_BOTS],bp_screen_until[MAX_BOTS];
static unsigned bp_primary_at[MAX_BOTS];
static char *bp_primary_life[MAX_BOTS];
static int bp_has_screen(int);
static int bp_start_screen(int,const float *,Downed *,const BPRescue *);
static BPGap bp_gaps[MAX_BOTS][MAX_BOTS];
static int bf_smoked(const float *,const float *);
static void bp_exit_rescue(int,char *,const float *);
static int bp_observe_gap(int i,char *self,char *who,char *foe){
    int j=bot_index(who);
    if(j<0 || j>=MAX_BOTS || j==i || player_vehicle(who))return 0;
    BotDrive *d=DRIVE(j);
    int fire=0,reload=0;
    for(int k=0;k<d->nact && k<5;k++){
        fire|=d->act[k]==ACT_FIRE;
        reload|=d->act[k]==ACT_RELOAD;
    }
    return bp_gap(&bp_gaps[i][j],(uintptr_t)self,(uintptr_t)foe,H->frame,1,reload,fire);
}
static unsigned bp_next_scan[MAX_BOTS], bp_hold_off[MAX_BOTS];
static BPRescueProgress bp_rescue_path[MAX_BOTS];
static float bp_metres(const float *a, const float *b) {
    float x=a[0]-b[0], y=a[1]-b[1], z=a[2]-b[2];
    return sqrtf(x*x+y*y+z*z);
}
static unsigned bp_rescue_lane(int i,const float *me,const Downed *e,BPRescue *run){
    char *self=player_soldier(H->bots[i]);
    float yaw=0;
    if(!self || !safe_read(self+OFF_SOLDIER_YAW,&yaw,4))return 0;
    unsigned flags=BP_CLEAR;
    char *roster[128];
    int team=player_team(H->bots[i]), n=all_players(roster,128);
    if (n<=0 || n>128 || (team!=1 && team!=2)) return 0;
    float pts[3][3]={{me[0],me[1]+1.35f,me[2]},
        {e->pos[0],e->pos[1]+1.0f,e->pos[2]},
        {(me[0]+e->pos[0])*.5f,(me[1]+e->pos[1])*.5f+1.35f,(me[2]+e->pos[2])*.5f}};
    for(int j=0;j<n;++j) {
        if(player_team(roster[j])!=3-team)continue;
        char *soldier=player_soldier(roster[j]);
        float eye[3];
        if(!soldier)continue;
        if(!safe_read(soldier+OFF_SOLDIER_POS,eye,12))return 0;
        eye[1]+=1.6f;
        float d0=bp_metres(eye,pts[0]),d1=bp_metres(eye,pts[1]),d2=bp_metres(eye,pts[2]);
        if(!isfinite(d0+d1+d2))return 0;
        float closest=fminf(d0,fminf(d1,d2));
        if(closest>60)continue;
        int a=can_see(eye,pts[0],d0),b=can_see(eye,pts[1],d1),c=can_see(eye,pts[2],d2);
        if(!a && !b && !c)continue;
        int seen=a && !bf_smoked(eye,pts[0]) &&
            (eye[0]-me[0])*sinf(yaw)+(eye[2]-me[2])*cosf(yaw)>d0*.5f;
        if(seen && bp_observe_gap(i,self,roster[j],soldier)){flags|=BP_RELOAD_GAP;continue;}
        if(seen && run){
            run->known=1;memcpy(run->danger,eye,12);run->danger[1]-=1.6f;
        }
        if((!b || bf_smoked(eye,pts[1])) && (!c || bf_smoked(eye,pts[2])) &&
           (!a || bf_smoked(eye,pts[0]))){flags|=BP_SCREEN;continue;}
        /* A protected casualty with a short exposed approach is viable. */
        if(!b && !c && closest>4)continue;
        flags|=BP_EXPOSED;
        if(!run || seen)break;
    }
    return flags;
}
static int bp_route_clear(int i,const float *p,const Downed *e){
    unsigned lane=bp_rescue_lane(i,p,e,NULL);
    return lane && !(lane&BP_EXPOSED);
}
static unsigned bp_since_hit(int i) {
    return g_hitAt[i]? H->frame-g_hitAt[i] : 0xffffffffu;
}

/* Keep the last few metres on the casualty's floor. The normal waypoint
   can end at the centre of a neighbouring grid cell. */
static int bp_final_clear(const float *p,const float *goal){
    float a[]={p[0],p[1]+.55f,p[2]},b[]={goal[0],goal[1]+.55f,goal[2]};
    if(ray_hit(a,b,NULL,NULL)>0)return 0;
    a[1]+=.8f;b[1]+=.8f;
    if(ray_hit(a,b,NULL,NULL)>0)return 0;
    float mid[]={(a[0]+b[0])*.5f,(a[1]+b[1])*.5f-.45f,(a[2]+b[2])*.5f};
    float low[]={mid[0],mid[1]-1.7f,mid[2]};
    return ray_hit(mid,low,NULL,NULL)>0;
}

typedef struct {float point[3];unsigned until,tried;} BPSide;
static BPSide bp_side_step[MAX_BOTS];
/* A single alternate approach during a stalled assignment. Check both
   short legs, the landing floor and enemy sight lines before committing. */
static void bp_rescue_adjust(int i,const float *p,const Downed *e,float dist){
    BPSide *a=bp_side_step+i;
    if(a->tried || !bp_rescue_side(dist,p[1]-e->pos[1],H->frame-bp_rescue_path[i].since,
                                     DOWNED_WINDOW_FRAMES-(H->frame-e->at)))return;
    a->tried=1;
    float x=(e->pos[0]-p[0])/dist,z=(e->pos[2]-p[2])/dist;
    float along=fminf(2.3f,dist*.68f);
    for(int k=0;k<2;k++){
        float side=(i+k)%2?1.15f:-1.15f;
        float top[]={p[0]+along*x+side*z,p[1]+1,p[2]+along*z-side*x};
        float bottom[]={top[0],p[1]-.75f,top[2]},floor[3];
        if(!ray_hit(top,bottom,floor,NULL) || !(fabsf(floor[1]-p[1])<.46f) ||
           fabsf(floor[1]-e->pos[1])>.7f || !bp_final_clear(p,floor) ||
           !bp_final_clear(floor,e->pos) || !bp_route_clear(i,floor,e))continue;
        memcpy(a->point,floor,12);a->until=H->frame+51;
        bot_log("field: rescue_step b=%d range=%.2f",i,dist);
        return;
    }
}
static int bp_walk_to_body(int i,BotDrive *d,const float *p,float yaw){
    if(!g_reviving[i] || !d->manual || d->mode!=1 || g_gliding[i] ||
       d->enemy || g_inCover[i] || H->frame<d->vaultUntil || H->frame<d->sideUntil)return 0;
    Downed *e=g_revTarget[i];
    if(!e || !e->player || e->medic!=i+1)return 0;
    BPSide *a=bp_side_step+i;
    if(a->until && bp_metres(p,a->point)<.4f)a->until=0;
    int adjusting=H->frame<a->until;
    const float *goal=adjusting?a->point:e->pos;
    float dx=goal[0]-p[0],dz=goal[2]-p[2],dist=hypotf(dx,dz);
    if((adjusting?!(dist>.18f && dist<3.25f):!bp_final_approach(dist,p[1]-goal[1])) ||
       !bp_final_clear(p,goal))return 0;
    float forward=(dx*sinf(yaw)+dz*cosf(yaw))/dist,side=(dx*cosf(yaw)-dz*sinf(yaw))/dist;
    float speed=dist<1.4f?.70f:1.f;
    float turn=atan2f(side,forward);
    turn=bp_arc(bp_nav_turn+i,player_soldier(H->bots[i]),H->frame,yaw+turn,yaw,1);
    d->fwd=speed*fmaxf(.18f,forward);d->strafe=bp_strafe_input(speed*side);d->sprint=0;
    d->turn=fmaxf(-1,fminf(1,TURN_SIGN*turn*.56f));
    return 1;
}
/* Steer first, then request sprint/jump only on a clear, grounded leg. */
static void bp_rescue_drive(int i,BotDrive *d){
    if(bp_primary_at[i] && H->frame>=bp_primary_at[i]){
        if(!g_reviving[i] && !g_inject[i].n && H->frame-bp_primary_at[i]<5 &&
           bp_primary_life[i]==player_soldier(H->bots[i]) && !player_vehicle(H->bots[i])){
            g_inject[i].hash[0]=IN_PRIMARY;g_inject[i].val[0]=1;g_inject[i].n=1;
            d->swapAt=H->frame;
        }
        bp_primary_at[i]=0;
    }
    if(!g_reviving[i] || !d->manual || !d->mode || g_revStep[i] || d->enemy ||
       d->fwd<.94f || fabsf(d->turn)>.30f || H->frame<d->vaultUntil || g_gliding[i])return;
    Downed *e=g_revTarget[i];float p[3];
    char *so=player_soldier(H->bots[i]);
    if(!so || !e || !safe_read(so+OFF_SOLDIER_POS,p,12))return;
    float r=bp_metres(p,e->pos);
    if(r>3.3f)d->sprint=1;
    BPRescue *run=bp_rescue+i;
    if(run->jump || r<7 || r>16 || H->frame<d->jumpUntil || fabsf(p[1]-e->pos[1])>.6f ||
       (bp_hand[i].jumped && GetTickCount()-bp_hand[i].jump_at<2400))return;
    float q[]={p[0]+3*sinf(d->yaw),p[1],p[2]+3*cosf(d->yaw)};
    float top[]={q[0],q[1]+.55f,q[2]},low[]={q[0],q[1]-.5f,q[2]};
    if(!bp_final_clear(p,q) || !ray_hit(top,low,NULL,NULL))return;
    d->jumpStart=H->frame;d->jumpUntil=H->frame+5;run->jump=1;
    bp_hand[i].jumped=1;bp_hand[i].jump_at=GetTickCount();
    bot_log("policy: rescue_jump medic=%d",i);
}
static void bp_paddles(int i,BotDrive *d,char *so,Downed *e,const float *me){
    unsigned f=H->frame,left=DOWNED_WINDOW_FRAMES-(f-e->at);
    BPRescue *run=bp_rescue+i;
    float dist=hypotf(me[0]-e->pos[0],me[2]-e->pos[2]),dy=me[1]-e->pos[1];
    if(bp_screening[i]){
        if(e->team!=player_team(H->bots[i]) || e->medic!=i+1 || player_vehicle(H->bots[i]) ||
           e->released || e->removed || f-bp_screening[i]>50){
            end_revive(i,"screen canceled");return;
        }
        if(f-bp_screening[i]<45 && d->manual)return;
        bp_stop_screen(i);
        if(!bp_screen_until[i] && !(run->style&(BP_PLAYER|BP_RISK))){
            end_revive(i,"smoke unavailable");return;
        }
        d->manual=d->on=1;bp_rescue_path[i].since=f;
    }
    if(!isfinite(dist+dy) || fabsf(dy)>2.5f || (dist<=3.25f && fabsf(dy)>=.85f) ||
       e->medic!=i+1 || e->team!=player_team(H->bots[i]) || player_vehicle(H->bots[i]) ||
       g_gliding[i] || e->removed || e->released || !d->manual){
        end_revive(i,"invalid rescue or different floor");return;
    }
    if(left<(!g_revStep[i]?36u:g_revStep[i]==1?(g_revAt[i]>f?g_revAt[i]-f:0)+3:0)){
        end_revive(i,"insufficient charge time");return;
    }
    if(f>=bp_next_scan[i]){
        bp_next_scan[i]=f+12;
        unsigned lane=bp_rescue_lane(i,me,e,run);
        if(!lane){end_revive(i,"missing route data");return;}
        if((lane&BP_EXPOSED) && f>=bp_screen_until[i] && !(run->style&(BP_PLAYER|BP_RISK)) && dist>3.25f &&
           !bp_rescue_style(lane,0,e->at,bot_index(e->player))){
            bp_hold_off[i]=f+45;end_revive(i,"unsafe sight line");return;
        }
        run->style=(run->style&(BP_PLAYER|BP_RISK))|lane;
    }
    int reach=bp_in_reach(dist,dy);
    if(!reach && bp_rescue_stalled(&bp_rescue_path[i],bp_metres(me,e->pos),f)){
        bp_hold_off[i]=f+120;end_revive(i,"route obstructed");return;
    }
    if(!reach)bp_rescue_adjust(i,me,e,dist);
    int clear=dist<=.4f || (dist<=3.25f && bp_final_clear(me,e->pos));
    if((reach && !clear) || (g_revStep[i]==2 && (!clear || dist>3.25f))){
        end_revive(i,"body obstructed or out of reach");bp_hold_off[i]=f+45;return;
    }
    d->enemy=NULL;d->nact=0;d->sprint=0;
    if(!reach){
        d->mode=1;d->tx=e->pos[0];d->tz=e->pos[2];g_stopNear[i]=.48f;
    }else{
        d->mode=0;d->turn=d->strafe=d->fwd=0;g_stopNear[i]=0;
    }
    if(!clear || f<d->vaultUntil || f<d->jumpUntil){
        d->aimOn=0;g_aimPtOn[i]=0;
        if(g_revStep[i]==1 && f-d->swapAt>20 && g_inject[i].n &&
           (g_inject[i].hash[0]==IN_GADGET1 || g_inject[i].hash[0]==IN_GADGET2))g_inject[i].n=0;
        return;
    }
    if(!g_revStep[i]){
        int slot=kit_gadget_action(H->bots[i],"defib");
        if(slot!=ACT_GADGET1 && slot!=ACT_GADGET2){end_revive(i,"no defib");return;}
        bp_charge_frames[i]=0;g_revStep[i]=1;g_revAt[i]=f+32;
        g_inject[i].hash[0]=slot==ACT_GADGET1?IN_GADGET1:IN_GADGET2;
        g_inject[i].val[0]=1;g_inject[i].n=1;d->swapAt=f;
        bot_log("policy: defib_draw medic=%d target=%d slot=%d distance=%.2f",i,bot_index(e->player),slot,dist);
    }
    if(f-d->swapAt>20 && g_inject[i].n &&
       (g_inject[i].hash[0]==IN_GADGET1 || g_inject[i].hash[0]==IN_GADGET2))g_inject[i].n=0;
    d->aimOn=1;d->aimAt[0]=0;g_aimPtOn[i]=2;memcpy(g_aimPt[i],e->pos,12);
    if(reach){
        d->act[d->nact++]=ACT_CROUCH;
        /* Close the final half step while charging, staying in reach.
           Aim drives heading, so never step forward while facing away. */
        float yaw;
        if(dist>.66f && fabsf(dy)<.42f && safe_read(so+OFF_SOLDIER_YAW,&yaw,4) &&
           (e->pos[0]-me[0])*sinf(yaw)+(e->pos[2]-me[2])*cosf(yaw)>.92f*dist)
            d->fwd=.31f;
    }
    if(g_revStep[i]==1 && f>=g_revAt[i] && dist<2.2f){
        g_revStep[i]=2;g_revAt[i]=f+bp_charge_time(run->style,left,bp_since_hit(i));
    }
    if(g_revStep[i]!=2)return;
    if(!reach || bp_charge_frames[i]<3 ||
       (f<g_revAt[i] && bp_charge_frames[i]<bp_charge_time(run->style,60,bp_since_hit(i)))){
        d->act[d->nact++]=ACT_FIRE;return;
    }
    e->released=f;e->helper=so;
    float wait=-1;
    safe_read(e->player+OFF_PLAYER_SPAWN_TIMER,&wait,4);
    bot_log("policy: defib_release medic=%d bot=%d",i,bot_index(e->player));
    bot_log("policy: defib_input medic=%d charged=%u down_frames=%u timer=%.2f style=%u",
            i,bp_charge_frames[i],f-e->at,wait,run->style);
    end_revive(i,"paddles released");
    /* Give release its own input frames while escape steering begins. */
    g_inject[i].n=0;bp_primary_at[i]=f+3;bp_primary_life[i]=so;
    bp_hold_off[i]=f+90;
    bp_exit_rescue(i,so,me);
}
