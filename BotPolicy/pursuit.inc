/* One randomized choice per observation window. Read only dated sightings,
   friendly markers and noisy bearings. No enemy handle survives collection. */
#include "pursuit.h"
typedef struct {
    char *body;
    int team,kind,go,contact,fired,used;
    unsigned eye,at,until,next;
    unsigned check,aidAt;
    float aid,range;
    float sight[3],hp,goal[3],order[3],start,hp0,prob,x[BPU_DIM];
} BPUState;
static BPUState bpu[MAX_BOTS];
static float bpu_raid_cost(int i,int kind,const float *from,const float *to){
    float drive=bp_raid_drive(i);
    if(!(drive>0) || DRIVE(i)->manual || DRIVE(i)->enemy || g_hunt[i][0] ||
       bp_since_hit(i)<40)return 0;
    int k=bp_raid_goal(i);
    if(k<0 || k>=32 || k>=g_flagN || !bp_flags[k].valid)return 0;
    return bpu_detour(drive,kind,from,to,bp_flags[k].pos);
}
static BPUState *bpu_owner(int i,char *so,int team){
    BPUState *b=bpu+i;
    if(b->body!=so || b->team!=team)*b=(BPUState){.body=so,.team=team};
    return b;
}
static void bpu_see(int i,char *so,int team,const float *p,char *seen){
    if(!bp_active || !seen || !sane_pos(p))return;
    BPUState *b=bpu_owner(i,so,team);
    if(!b->eye || bp_metres(b->sight,p)>3)b->aidAt=0;
    b->eye=H->frame;memcpy(b->sight,p,12);
    b->hp=soldier_health(seen);
    if(b->hp<100 && (!b->aidAt || H->frame-b->aidAt>=30)){
        b->aidAt=H->frame;b->aid=0;
        float *me=bp_team[i].position;
        float eye[]={me[0],me[1]+bf_eye_height(so),me[2]};
        for(int k=0;k<g_packN;k++){
            float q[3];
            if(g_packKind[k]!=PACK_HEAL || !pack_valid(g_pack[k]) ||
               !safe_read(g_pack[k]+0x140,q,12) || !sane_pos(q) ||
               fabsf(q[1]-p[1])>1.4f || bp_metres(q,p)>4)continue;
            q[1]+=.25f;
            if(bf_line_open(eye,q)){b->aid=1;break;}
        }
    }
    if(b->at && H->frame-b->at>=12)b->contact=1;
    if(b->until && b->used)g_pathAt[i]=0;
    b->until=0;
}
/* Approximate incoming help using distinct, dated team markers and reports.
   Teammates may be reporting the same contact from several viewpoints. */
static float bpu_assess(int i,BPUState *b,const float *p,float hp,float range,
                        float ammo,int starting){
    unsigned f=H->frame;
    BPTeam *s=bp_team+i;
    float known[4][3],pressure=0;int n=0,friends=0;
    for(int j=0;j<bp_mark_count+H->botCount+64;j++){
        const float *q;
        if(j<bp_mark_count+64){
            BPMarker *m=j<bp_mark_count?bp_marks+j:bp_events+(j-bp_mark_count);
            if(m->team!=s->team || f>=m->until || !m->recorded || f-m->recorded>120)continue;
            q=m->pos;
        }else{
            int k=j-bp_mark_count-64;BPTeam *t=bp_team+k;
            if(!t->mobile || t->team!=s->team)continue;
            friends+=k!=i && bp_metres(t->position,p)<13;
            if(!t->reported || f-t->reported>130)continue;
            q=t->contact;
            if(bp_react[k].body==t->body && bp_react[k].fired && f-bp_react[k].fired<65 &&
                bp_metres(q,b->goal)<6)pressure=1;
        }
        if(n>=4 || fabsf(q[1]-b->goal[1])>3)continue;
        float dist=bp_metres(q,b->goal);
        if(!(dist>4.5f && dist<21))continue;
        int duplicate=0;
        for(int k=0;k<n;k++)if(bp_metres(q,known[k])<4)duplicate=1;
        if(!duplicate)memcpy(known[n++],q,12);
    }
    if(b->kind==BPU_SIGHT && bp_react[i].body==s->body && bp_react[i].fired &&
       f-bp_react[i].fired<60 && f-b->eye<65)pressure=1;
    float aid=b->kind==BPU_SIGHT && b->aidAt && f-b->aidAt<240?b->aid:0;
    float travel=fmaxf(0,range-6)/5.6f+.6f*fabsf(p[1]-b->goal[1]);
    float est=b->kind==BPU_SIGHT?bpu_project(b->hp,(f-b->eye)/60.f+travel,aid,pressure):100;
    float weak=(1-est*.01f)*bf_unit(1-(f-b->eye)/420.f);
    float risk=bf_unit((bp_since_hit(i)<120?.45f:0)+.28f*n+
                       bf_unit((b->hp0-hp)/35.f)+.22f*(1-ammo));
    float stall=starting?0:bf_unit(1-(b->range-range)/2.4f);
    b->range=range;
    float value=bpu_value(weak,bf_unit(hp*.01f),bf_unit(n/3.f),risk,
        bf_unit(travel/5),stall,aid,pressure,bf_unit(friends*.25f),ammo);
    if(!starting){
        float detour=bpu_raid_cost(i,b->kind,p,b->goal);
        float cancel=bpu_cancel_chance(bpu_abort(value),detour);
        int stop=(bf_mix(f*9931u+173u*i+b->at)>>8)/16777216.f<cancel;
        if(bpg_trial)bot_log("pursuit: check b=%d kind=%d weak=%.2f est=%.1f aid=%.0f pressure=%.0f help=%d risk=%.2f cancel=%.3f stop=%d at=%u state %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
            i,b->kind,b->x[13],est,aid,pressure,n,risk,cancel,stop,b->at,
            weak,bf_unit(hp*.01f),bf_unit(n/3.f),risk,bf_unit(travel/5),stall,aid,pressure,bf_unit(friends*.25f),ammo);
        if(stop){b->until=0;if(b->used)g_pathAt[i]=0;}
    }
    return value;
}
static int bpu_busy(int i,BotDrive *d){
    return d->manual || d->enemy || g_hunt[i][0] || d->mode!=3 || g_reviving[i] || g_giveOn[i] ||
        g_gliding[i] || g_repVeh[i] || g_placeAt[i] || g_nadeAt[i] || g_boardUntil[i] ||
        g_aimPtOn[i] || g_inCover[i] || g_rocketVeh[i] || g_hold[i] || g_passive[i] ||
        bp_react[i].stage || bf_exiting(i) || (br_moves[i].rank>=8 && br_moves[i].until>H->frame)
#ifdef BP_JOBS
        || bpl_state[i].n
#endif
        ;
}
static void bpu_goal(int i,char *so,const float *p,float *x,float *y,float *z){
    BPUState *b=bpu+i;BotDrive *d=DRIVE(i);
    if(!b->until)return;
    if(!bp_active || H->frame>=b->until || so!=b->body || b->team!=bp_team[i].team ||
       bpu_busy(i,d) || bp_since_hit(i)<40 || bp_metres(b->goal,p)<4.5f){
        if(b->used)g_pathAt[i]=0;
        b->until=0;return;
    }
    if(!b->used)g_pathAt[i]=0;
    b->used++;*x=b->goal[0];*y=b->goal[1];*z=b->goal[2];
}
static int bpu_skip(int i,const float *p){
    BPUState *b=bpu+i;
    if(!bp_active)return 0;
    if(b->at && b->body==bp_team[i].body && b->team==bp_team[i].team &&
       H->frame-b->at<240 && bp_metres(p,b->goal)<10)return 1;
    /* Other map markers and squad reports can also request a movement
       override. Do not let those bypass the sampled pursuit decision. */
    return bpu_raid_cost(i,BPU_RADAR,bp_team[i].position,p)>.4f;
}
static void bpu_review(int i,BPUState *b,const float *p,float hp,int lost){
    float progress=lost?0:b->start-hypotf(p[0]-b->order[0],p[2]-b->order[2]);
    float reward=bpu_reward(lost,b->contact,b->fired,(b->hp0-hp)*.01f,progress);
    float *x=b->x;
    if(bpg_trial)bot_log("pursuit: sample %u %d %d %d %d %.4f %.4f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
        b->at,i,b->kind,b->go,b->used,b->prob,reward,x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8],x[9],x[10],x[11],x[12],x[13],x[14]);
    b->at=b->until=0;
}
static void bpu_tick(void){
    if(!bp_active || !g_nav || g_navBuilding || is_rush_mode())return;
    unsigned f=H->frame;
    for(int i=f%12;i<H->botCount;i+=12){
        BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);BPReact *r=bp_react+i;
        char *so=player_soldier(H->bots[i]);
        BPUState *b=bpu+i;
        if(b->at && (so!=b->body || !so || s->team!=b->team))bpu_review(i,b,NULL,0,1);
        b=bpu_owner(i,so,s->team);
        if(!so || s->body!=so || s->team<1 || s->team>2)continue;
        float *p=s->position,hp=soldier_health(so);
        if(b->at){
            if(r->body==so && r->fired>b->at)b->fired=1;
            if(f<b->until && f>=b->check && b->used && s->mobile && hp>0 && !bpu_busy(i,d)){
                int mag,res;
                float ammo=bf_primary(H->bots[i],&mag,&res)?bf_unit(mag/20.f):.5f;
                bpu_assess(i,b,p,hp,bp_metres(p,b->goal),ammo,0);
                b->check=f+60;
            }
            if(hp<=0 || f-b->at>=240)bpu_review(i,b,p,hp,hp<=0);
            continue;
        }
        if(!s->mobile || hp<12 || f<b->next || bpu_busy(i,d) || bp_since_hit(i)<40 ||
           !sane_pos(p) || !isfinite(d->tx+d->tz) || player_vehicle(H->bots[i]))continue;
        int kind=0;unsigned at=0;float q[3],best=55;
        if(b->eye && f-b->eye<145 && b->hp>0){
            kind=BPU_SIGHT;at=b->eye;memcpy(q,b->sight,12);
        }else if(r->body==so && r->heard && f-r->heard<62){
            kind=BPU_STEP;at=r->heard;memcpy(q,r->sound,12);
        }else{
            for(int j=0;j<bp_mark_count+64;j++){
                BPMarker *m=j<bp_mark_count?bp_marks+j:bp_events+(j-bp_mark_count);
                if(m->team!=s->team || m->armor || f>=m->until || !m->recorded || f-m->recorded>105)continue;
                float dist=bp_metres(p,m->pos);
                if(dist<best && dist>6){kind=BPU_RADAR;best=dist;at=m->recorded;memcpy(q,m->pos,12);}
            }
            for(int j=0;j<bp_walk_count;j++){
                BPWalker *w=bp_walk+j;
                if(w->team!=3-s->team || fabsf(w->pos[1]-p[1])>6)continue;
                int k=bot_index(w->who);
                if(k<0 || bp_react[k].body!=w->body)continue;
                unsigned fire=bp_react[k].fired;
                if(!fire || f-fire>22)continue;
                float range=bp_metres(w->pos,p);
                if(!(range>6 && range<38 && range*1.4f<best))continue;
                float a=atan2f(w->pos[0]-p[0],w->pos[2]-p[2])+
                        ((int)(bf_mix(i*771u+fire)%29)-14)*.018f;
                float radius=roundf(range*.2f)*5;
                q[0]=p[0]+sinf(a)*radius;q[2]=p[2]+cosf(a)*radius;q[1]=p[1];
                kind=BPU_GUN;at=fire;best=range*1.4f;
            }
        }
        if(!kind || !sane_pos(q))continue;
        float goal[3],dist=bp_metres(p,q);
        if(dist<5 || dist>55 || fabsf(q[1]-p[1])>7 ||
           !nav_snap(g_nav,q[0],q[1],q[2],goal) || bp_metres(q,goal)>3.4f ||
           fabsf(goal[1]-q[1])>1.65f || nav_is_water(g_nav,goal[0],goal[1],goal[2]))continue;
        int friends=0,peers=0,mag=0,res=0;
        for(int j=0;j<H->botCount;j++)if(i!=j && bp_team[j].mobile && bp_team[j].team==s->team){
            friends+=bp_metres(p,bp_team[j].position)<13;
            peers+=bpu[j].until>f && bp_metres(goal,bpu[j].goal)<10;
        }
        float ammo=bf_primary(H->bots[i],&mag,&res)?bf_unit(mag/20.f):.5f;
        /* Keep the original mission as the progress reference for the
           whole outcome window, even when steering via a short waypoint. */
        int raid=bp_raid_drive(i)>0?bp_raid_goal(i):-1;
        b->order[0]=raid>=0?bp_flags[raid].pos[0]:d->tx;
        b->order[2]=raid>=0?bp_flags[raid].pos[2]:d->tz;
        b->start=hypotf(b->order[0]-p[0],b->order[2]-p[2]);
        float alignment=(b->start-hypotf(b->order[0]-goal[0],b->order[2]-goal[2]))/fmaxf(1,dist);
        float weak=bpu_weak(kind,b->hp,f-at);
        float x[BPU_DIM]={1,kind==1,kind==2,kind==3,kind==4,dist/55.f,bf_unit(hp/100),
            ammo,bf_unit((f-at)/150.f),bf_unit(friends*.25f),bf_unit(peers*.5f),alignment,
            s->front!=0,weak,fabsf(goal[1]-p[1])/8};
        memcpy(b->goal,goal,12);memcpy(b->x,x,sizeof x);
        b->kind=kind;b->at=f;b->hp0=hp;b->next=f+275+i%37;
        b->check=f+60;
        float value=bpu_assess(i,b,p,hp,dist,ammo,1);
        float base=bf_unit(.78f*bpu_probability(x)+.22f*(1-bpu_abort(value)));
        float detour=bpu_raid_cost(i,kind,p,goal);
        b->prob=bpu_start_chance(base,detour);
        b->contact=b->fired=b->used=0;
        b->go=(bf_mix(f*5467u+9817u*i+at*31u)>>8)/16777216.f<b->prob;
        b->until=b->go?f+174:0;
        if(bpg_trial && detour>0)
            bot_log("pursuit: raid b=%d at=%u kind=%d detour=%.3f base=%.3f prob=%.3f go=%d",
                    i,f,kind,detour,base,b->prob,b->go);
    }
}
