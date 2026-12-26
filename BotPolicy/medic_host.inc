#include "medic.h"
static int can_see(const float *, const float *, float);
static unsigned g_hitAt[MAX_BOTS];
static BPSafety bp_area[MAX_BOTS];
static unsigned bp_next_scan[MAX_BOTS], bp_hold_off[MAX_BOTS];
static BPRescueProgress bp_rescue_path[MAX_BOTS];
static float bp_metres(const float *a, const float *b) {
    float x=a[0]-b[0], y=a[1]-b[1], z=a[2]-b[2];
    return sqrtf(x*x+y*y+z*z);
}
static int bp_route_clear(int i, const float *me, const Downed *e) {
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
        /* A close enemy on the other side of a solid wall cannot cover
           this route. Check the entire lane even on the last approach. */
        if(closest<=1.5f || bp_medic_danger(closest,can_see(eye,pts[0],d0),
             can_see(eye,pts[1],d1),can_see(eye,pts[2],d2)))return 0;
    }
    return 1;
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
    if(!g_reviving[i] || g_revStep[i] || !d->manual || d->mode!=1 || g_gliding[i] ||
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
    float speed=dist<1.65f?.65f:.98f;
    float turn=atan2f(side,forward);
    turn=bp_arc(bp_nav_turn+i,player_soldier(H->bots[i]),H->frame,yaw+turn,yaw,1);
    d->fwd=speed*fmaxf(.18f,forward);d->strafe=speed*side;d->sprint=0;
    d->turn=fmaxf(-1,fminf(1,TURN_SIGN*turn*.56f));
    return 1;
}
