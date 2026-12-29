/* Check for a low lip along the planned route before repeated side steps
   turn into a long loop. Uses the existing server's validated vault path. */
#include "lip.h"
static BPLip bp_lips[MAX_BOTS];
static int bp_lip_try(int i,char *so,BotDrive *d,const float *p,float *x,float *z){
    unsigned f=H->frame;
    BPLip *s=bp_lips+i;
    if((f+7u*i)%10)return 0;
    int riser=g_nav && !g_navBuilding && bp_lip_riser(p,d->tx,d->tz) && bpn_metro_grid(g_nav);
    int missing=!g_pathN[i] && (riser || (g_pathAt[i] && hypotf(d->tx-p[0],d->tz-p[2])>45));
    if(!bp_active || !g_nav || g_navBuilding ||
       strcmp(g_nav->level,"XP0_Metro_ConquestLarge0") ||
       d->mode!=3 || d->manual || d->enemy || d->nact || !so ||
       g_hold[i] || g_reviving[i] || g_giveOn[i] || g_placeAt[i] ||
       g_boardUntil[i] || g_repVeh[i] || g_rocketVeh[i] || g_gliding[i] ||
       g_inCover[i] || g_aimPtOn[i] || g_prone[i] || !bp_team[i].mobile ||
       bp_team[i].body!=so || !sane_pos(p) || f<d->vaultUntil ||
       (g_hitAt[i] && f-g_hitAt[i]<70) || (!missing && (g_pathK[i]<0 ||
       g_pathK[i]>=g_pathN[i] || g_pathN[i]>BOT_PATH_MAX))){
        s->count=0;return 0;
    }
    /* A small disconnected platform may have no first waypoint at all.
       Use the distant order as a probe direction only. All height,
       landing and shoulder checks still run before a vault can start. */
    const float goal[]={d->tx,p[1],d->tz};
    const float *w=missing?goal:g_path[i]+3*g_pathK[i];
    /* Match the direction of the next real leg when on the raised lip.
       Do not query it by steering towards a temporary lateral detour. */
    if(!missing && g_pathK[i]+1<g_pathN[i] && bpl_range(p,w)<1.45f &&
       w[1]-p[1]>.55f && w[1]-p[1]<1.2f)w+=3;
    /* Recorded climbs crossed the step towards the raised pavement.
       The ordinary waypoint can change while the feet stay put. */
    const float raised[]={p[0]+2.55f,p[1]+1.f,p[2]-1.30f};
    if(riser)w=raised;
    if(!bp_lip_observe(s,so,g_nav->serial,f,p,w,d->tx,d->tz,riser))return 0;
    static unsigned spent;
    if(f==spent || f<d->jumpUntil || f<d->sideUntil || f<d->backUntil ||
       player_vehicle(H->bots[i]) || bpw_walk[i].plan.n || bpr_guided(i,so,p))return 0;
    spent=f;s->after=f+18;s->attempt=f;
    float yaw=atan2f(w[0]-p[0],w[2]-p[2]);
    float dx=sinf(yaw),dz=cosf(yaw);
    RayHit saved=g_lastHit;
    int valid=vault_plan(i,p,yaw);
    float rise=g_vaTop[i]-.35f-p[1];
    float *land=g_vaP1[i];
    valid=valid && bp_lip_landing(p,land,rise,dx,dz) &&
          (!riser || (land[1]-p[1]>.72f && land[1]-p[1]<1.18f)) &&
          !nav_is_water(g_nav,land[0],land[1],land[2]);
    /* Reject side walls or a low overhead obstacle along the crossing. */
    if(valid){
        int mask=g_rayMask,flags=g_rayFlags;
        g_rayMask=0xffff;g_rayFlags=0x14;
        for(int side=-1;side<=1 && valid;side+=2){
            float u=.25f*dz*side,v=-.25f*dx*side;
            float a[]={p[0]+u,p[1]+rise+.53f,p[2]+v};
            float b[]={land[0]+u,a[1],land[2]+v},hit[3],normal[3];
            valid=ray_hit(a,b,hit,normal)==0;
        }
        g_rayMask=mask;g_rayFlags=flags;
    }
    g_lastHit=saved;
    if(!valid)return 0;
    s->after=f+180;s->accepted=f;
    g_vaAt[i]=f;d->vaultUntil=f+VA_FRAMES;
    d->jumpStart=f;d->jumpUntil=f+12;
    d->progAt=f;d->px=p[0];d->pz=p[2];
    /* Drop the old exit plan, including any outstanding worker result.
       Its origin is on the near side. The landing gets a fresh search. */
    BPLState *a=bpl_state+i;
    a->n=a->published=a->trail.n=0;
    a->after=f+VA_FRAMES+30;
    bf_exit[i].until=0;
    *x=land[0];*z=land[2];
#ifdef BP_NAV_RECORD
    bot_log("navigation: lip b=%d tick=%u from=%.2f,%.2f,%.2f top=%.2f to=%.2f,%.2f,%.2f",
            i,f,p[0],p[1],p[2],rise,land[0],land[1],land[2]);
#endif
    return 1;
}
