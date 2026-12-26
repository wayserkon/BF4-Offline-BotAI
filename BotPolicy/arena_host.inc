/* Experimental policies only run in trials. An explicitly frozen spatial
   build has no reference team and records no decision vectors. */
#if defined(BF_SPATIAL_LIVE) && (defined(BF_DUEL) || defined(BF_ROLES) || !defined(BF_SPATIAL))
#error Mixed daily and trial models
#endif
#include "arena.h"
#include "arena_routes.h"
#ifndef BF_SPATIAL
#include "arena_weights.h"
#endif
typedef struct {
    char *body,*ally;
    unsigned at;
    int mate,action,side,contact,help,active,changed;
    float start[3],other[3],goal[3],dx,dz,hp,partner;
} V2Order;
static V2Order v2_window[MAX_BOTS][3];
static V2Order *v2_current[MAX_BOTS];
static unsigned v2_next[MAX_BOTS],v2_level_after[MAX_BOTS];
static int v2_enabled;
static int v2_free(int i){
    BotDrive *d=DRIVE(i);
    return bp_team[i].front && bp_can_rotate(i) && !g_hold[i] && !g_prone[i] &&
        !bp_reinforce[i] && !bp_rotate[i].phase && !g_inject[i].n && !g_aimPtOn[i] &&
        !g_repVeh[i] && !g_hideVeh[i] && !d->nact && d->mode==3 && !bf_exit[i].until &&
        H->frame>=d->jumpUntil && H->frame>=d->sideUntil && H->frame>=d->vaultUntil;
}
#ifdef BF_ROLES
#include "arena_roles.inc"
#endif
#ifdef BF_SPATIAL
#include "spatial.inc"
#endif
static void v2_tick(void){
    static int checked;
    if(!checked){
        checked=1;
#ifdef BF_SPATIAL_LIVE
        v2_enabled=1;
#else
        v2_enabled=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
#endif
    }
    if(!v2_enabled)return;
    unsigned f=H->frame;
    for(int i=0;i<H->botCount;i++){
#ifdef BF_SPATIAL
        sp_watch(i,f);
        continue;
#endif
#ifdef BF_ROLES
        v2_watch(i,f);
#endif
        BPTeam *s=bp_team+i;
        for(int n=0;n<3;n++){
            V2Order *a=&v2_window[i][n];
            if(!a->at)continue;
            BPTeam *m=bp_team+a->mate;
            int gone=s->body!=a->body || s->team!=a->side;
            int lost=a->mate>=H->botCount || a->ally!=m->body || m->team!=a->side;
            if(!gone && s->mobile && a->action>=5){
                float moved=(s->position[1]-a->start[1])*(a->action==5?1:-1);
                if(moved>=2.4f)a->changed=1;
            }
            if(!gone && DRIVE(i)->enemy)a->contact=1;
            if(!lost && DRIVE(a->mate)->enemy)a->help=1;
            if(gone || lost || f-a->at>=360){
                float dx=gone || !s->mobile?0:(s->position[0]-a->start[0])*a->dx+(s->position[2]-a->start[2])*a->dz;
                float dy=lost || !m->mobile?0:(m->position[0]-a->other[0])*a->dx+(m->position[2]-a->other[2])*a->dz;
                float hurt=gone?1:bf_unit((a->hp-soldier_health(s->body))/100);
                float ally=lost?1:bf_unit((a->partner-soldier_health(m->body))/100);
                bot_log("v2R %u %d %u %.3f %.3f %.3f %.3f %d %d %d %d %d %d",a->at,i,f-a->at,dx,dy,hurt,ally,
                   a->contact,a->help,gone,lost,a->active,a->changed);
                a->at=0;
                if(a==v2_current[i])v2_current[i]=NULL;
            }
        }
        V2Order *cur=v2_current[i];
        if(cur && (f-cur->at>=(cur->action>=5?330:120) || cur->changed ||
                   (cur->action<5 && !v2_free(i))))v2_current[i]=NULL;
    }
}
static int v2_order(int i,const float *p){
#ifdef BF_SPATIAL
    return sp_order(i,p);
#else
    unsigned f=H->frame;BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);
    if(!v2_enabled || !bp_active || !g_nav || g_navBuilding || !v2_free(i))return 0;
    V2Order *a=v2_current[i];
#ifdef BF_ROLES
    if(!a && f>=v2_next[i] && v2_post(i,p))return 1;
#endif
    if(!a){
        if(f<v2_next[i] || (f/15+i)%2)return 0;
        float dx=d->tx-p[0],dz=d->tz-p[2],dist=hypotf(dx,dz),hp=soldier_health(s->body);
        if(dist<9 || hp<45 || hp>150)return 0;
        dx/=dist;dz/=dist;
        int j=-1,threat=-1;
        float best=16,risk=0,range=40,x[20]={0},goals[2][3],stairs[2][3];
        for(int k=0;k<H->botCount;k++){
            BPTeam *m=bp_team+k;
            if(!m->mobile || m->team!=s->team || fabsf(p[1]-m->position[1])>3)continue;
            float r=bp_metres(p,m->position);
            if(r>30)continue;
            if(i!=k && r<16){
                if(r<best){j=k;best=r;}
                x[1]+=.5f;x[2]+=DRIVE(k)->enemy?.5f:0;
                x[3]+=DRIVE(k)->fwd>.4f?.5f:0;
                V2Order *peer=v2_current[k];
                if(peer && peer->action==2)x[14]+=.5f;
                if(peer && peer->action==3)x[15]+=.5f;
            }
            if(!m->reported || f-m->reported>=220 || fabsf(p[1]-m->contact[1])>9)continue;
            float tx=m->contact[0]-p[0],tz=m->contact[2]-p[2],faraway=hypotf(tx,tz);
            if(faraway<6 || faraway>40 || tx*dx+tz*dz<.25f*faraway)continue;
            float value=(1-(f-m->reported)/240.f)*(1-.6f*faraway/40);
            if(value>risk){risk=value;threat=k;range=faraway;}
        }
        if(threat<0 || j<0)return 0;
        x[0]=hp/100;x[4]=range/40;x[5]=risk;
        x[6]=d->sprint?1:d->fwd*.6f;x[7]=d->stuckN/3.f;
        x[8]=bf_smoked(p,bp_team[threat].contact);
        x[9]=!x[8] && bf_grenade[i]==BF_SMOKE && range>=11 && range<35 &&
                f>=bp_throw_after[i] && g_nadeLife[i]<2;
        int mask=3+(x[9]?16:0);
        for(int k=0;k<3;k++){
            float sign=k==0?-1:k==1?1:0;
            float dest[]={p[0]+dx*6+sign*dz*8,p[1],p[2]+dz*6-sign*dx*8},q[3];
            if(bp_side_node(p,dest,q)){
                x[10+k]=bf_unit(1-bp_metres(dest,q)/7);
                if(k<2 && x[10+k]>.48f){memcpy(goals[k],q,12);mask|=4<<k;}
            }
        }
        x[13]=((i/2)%3)*.5f;
        float rise=(bp_team[threat].contact[1]-p[1])/7.f;
        x[18]=rise;x[19]=-rise;
        if(f>=v2_level_after[i]){
            int root=nav_nearest_node(g_nav,p[0],p[1],p[2]);
            if(root>=0){
                float q[3];nav_node_pos(g_nav,root,q);
                if(fabsf(q[1]-p[1])<1.4f && bp_metres(p,q)<2.8f){
                    v2_routes(g_nav,root,dx,dz,x+16,stairs);
                    if(x[16]>.48f)mask|=32;
                    if(x[17]>.48f)mask|=64;
                }
            }
        }
        for(int k=0;k<20;k++)x[k]=bf_unit(x[k]);
        float prob[7];
        int action=v2_choose(v2_weights,x,mask,(bf_mix(f*9301u+i*5501u+9721u)>>8)/16777216.f,prob);
        if(action<0)return 0;
        for(int k=0;k<3;k++)if(!v2_window[i][k].at){a=&v2_window[i][k];break;}
        if(!a)return 0;
        v2_next[i]=f+120;
        int ok=action!=4 || bf_throw_plan(i,p);
        *a=(V2Order){.body=s->body,.ally=bp_team[j].body,.mate=j,.side=s->team,.at=f,
             .action=action,.dx=dx,.dz=dz,.hp=hp,.partner=soldier_health(bp_team[j].body),.active=ok};
        memcpy(a->start,p,12);memcpy(a->other,bp_team[j].position,12);
        if(action>=5){
            memcpy(a->goal,stairs[action-5],12);
            v2_level_after[i]=f+600;
            v2_next[i]=f+330;
        }else if(action==2 || action==3)memcpy(a->goal,goals[action-2],12);
        else {a->goal[0]=d->tx;a->goal[1]=p[1];a->goal[2]=d->tz;}
        bot_log("v2D %u %d %d %d %d %d %.7f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",
                f,i,j,s->team,mask,action,prob[action],x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8],x[9],x[10],x[11],x[12],x[13],x[14],x[15],x[16],x[17],x[18],x[19]);
        if(action==4)return ok;
        v2_current[i]=a;
        if(action>=2)g_pathN[i]=g_pathAt[i]=0;
    }
    if(a->action>=2){d->tx=a->goal[0];d->tz=a->goal[2];g_driveTy[i]=a->goal[1];g_stopNear[i]=1.4f;}
    return 1;
#endif
}
static void v2_drive(int i,BotDrive *d){
    V2Order *a=v2_current[i];
    if(!a || H->frame-a->at>=120 || a->body!=player_soldier(H->bots[i]) ||
       d->enemy || d->manual || d->mode!=3 || g_giveOn[i] || g_inCover[i] || g_gliding[i] ||
       g_reviving[i] || g_boardUntil[i] || g_placeAt[i] || g_nadeAt[i] || g_rocketVeh[i] ||
       d->nact || H->frame<d->vaultUntil || H->frame<d->jumpUntil || H->frame<d->sideUntil)return;
    if(!a->action){d->sprint=0;d->fwd=0;d->strafe=0;}
    else if(a->action==1 && d->fwd>.9f && fabsf(d->turn)<.15f)d->sprint=1;
}
