#include "duel.h"
#include "flow.h"
static BFTempo bf_tempo[MAX_BOTS];
/* Movement snapshots only. Sound can rotate a listener but cannot assign a target. */
typedef struct {char *who,*body;float pos[3],speed,yaw,motion,swing,vx,vz;int team,pose;} BPWalker;
static BPWalker bp_walk[128];
static int bp_walk_count;
typedef struct {
    char *body;
    unsigned lookAt,lookFor,nextListen,runAt,avoidAfter,holdAt,lastJump,report;
    unsigned probeAt,decided,regroup,anchor;
    int shelter,withdraw;
    float probeYaw,probePos[3];
    int stage,jump,covered;
    unsigned heard,fired,dangerAt,still,stepUntil,nextStep,guardAt,probeUntil;
    unsigned duckUntil,shiftUntil;
    float probePoint[3];
    float sound[3],lastDanger[3],slide,speed,mark[3],sideYaw;
    float lateral,routeX,routeZ;
    int motion,cue,attack;
    float bearing,elevation,goal[3],source[3],start[3];
} BPReact;
static BPReact bp_react[MAX_BOTS];
#include "exposure_host.inc"
static void bp_sample_steps(void){
    static unsigned last;
    if(H->frame-last<8)return;
    float dt=(H->frame-last)/60.f;last=H->frame;
    char *all[128]; int n=all_players(all,128),count=0;
    BPWalker next[128];
    for(int j=0;j<n && j<128;j++){
        char *p=all[j],*so=player_soldier(p);
        if(!so || player_vehicle(p))continue;
        BPWalker w={.who=p,.body=so,.team=player_team(p),.pose=(int)rd32(so+OFF_SOLDIER_POSE)};
        if(!safe_read(so+OFF_SOLDIER_POS,w.pos,12)||!safe_read(so+OFF_SOLDIER_YAW,&w.yaw,4))continue;
        for(int k=0;k<bp_walk_count && dt<.35f;k++){
            BPWalker *old=bp_walk+k;
            if(old->who!=p || old->body!=so)continue;
            if(fabsf(w.pos[1]-old->pos[1])<1.15f)
                w.speed=hypotf(w.pos[0]-old->pos[0],w.pos[2]-old->pos[2])/dt;
            if(w.speed>0 && w.speed<=9.5f){
                w.vx=.45f*old->vx+.55f*(w.pos[0]-old->pos[0])/dt;
                w.vz=.45f*old->vz+.55f*(w.pos[2]-old->pos[2])/dt;
            }
            w.motion=fmaxf(old->motion*.78f,bp_unit(w.speed/6.2f));
            w.swing=fmaxf(old->swing*.78f,bp_unit(fabsf(bp_angle(w.yaw-old->yaw))/.85f));
            break;
        }
        int id=bot_index(p);
        if(id>=0 && bp_react[id].body==so){
            BPReact *b=bp_react+id;
            b->speed=w.speed;
            if(!b->still || bp_metres(w.pos,b->mark)>.8f){
                b->still=H->frame;memcpy(b->mark,w.pos,12);
            }
        }
        next[count++]=w;
    }
    memcpy(bp_walk,next,count*sizeof(*next));bp_walk_count=count;
}
static void bp_listen(int i,const float *me,char *so){
    BPReact *b=bp_react+i;
    BotDrive *d=DRIVE(i);
    if((H->frame+i)%12 || H->frame<b->nextListen || d->manual || d->enemy ||
       g_gliding[i] || g_giveOn[i] || g_placeAt[i] || g_reviving[i] || g_rocketVeh[i] ||
       g_prone[i] || bp_since_hit(i)<110)return;
    int team=player_team(H->bots[i]),blocked=0;
    float yaw,best=0,bearing=0,range=0,speed=0,elevation=0;
    if(!safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return;
    for(int k=0;k<bp_walk_count;k++){
        BPWalker *w=bp_walk+k;
        if(w->team!=3-team)continue;
        float dy=w->pos[1]-me[1],r=bp_step_radius(w->speed,w->pose,dy,0);
        if(!r)continue;
        float dist=bp_metres(me,w->pos);
        if(dist<1 || dist>=r || r/dist<=best)continue;
        float angle=atan2f(w->pos[0]-me[0],w->pos[2]-me[2]);
        int ahead=cosf(angle-yaw)>.6f;
        float from[3]={me[0],me[1]+1.45f,me[2]},to[3]={w->pos[0],w->pos[1]+1,w->pos[2]};
        int wall=!can_see(from,to,bp_metres(from,to));
        if(ahead && !wall)continue;
        float strength=bp_step_radius(w->speed,w->pose,dy,wall)/dist;
        if(strength<1 || strength<=best)continue;
        bearing=angle;best=strength;blocked=wall;range=dist;speed=w->speed;
        /* Sound gives a rough floor, never the shooter's exact pitch. */
        elevation=dy>2?.19f:dy< -2?-.19f:0;
    }
    if(!best)return;
    b->bearing=bearing+((int)((i*31u+H->frame/12)%13)-6)*(blocked?.067f:.029f);
    bf_sound(i,so,me,b->bearing,range);
    b->heard=H->frame;
    float estimate=fmaxf(4,4*roundf(range*.25f));
    b->sound[0]=me[0]+estimate*sinf(b->bearing);b->sound[1]=me[1]+elevation*18;
    b->sound[2]=me[2]+estimate*cosf(b->bearing);
    b->elevation=elevation;
    b->lookAt=H->frame+7+i%8;b->lookFor=46;b->nextListen=H->frame+115+i%40;
    if(H->frame-b->report>480){
        bot_log("policy: steps bot=%d speed=%.1f dist=%.1f blocked=%d",i,speed,range,blocked);
        b->report=H->frame;
    }
}
/* Cover in the direction of attention, not just a wall behind us.
   Cache for stationary observers. A tagged escape goal alone is no proof. */
static int bp_sheltered(int i,const float *p,float yaw){
    BPReact *b=bp_react+i;
    if(!sane_pos(p) || !isfinite(yaw) || !rd64(EXE(RVA_RAYCASTER)))return 0;
    if(b->probeAt && H->frame-b->probeAt<28 && fabsf(wrap_pi(yaw-b->probeYaw))<.35f &&
       bp_metres(p,b->probePos)<.9f)return b->shelter;
    b->probeAt=H->frame;b->probeYaw=yaw;memcpy(b->probePos,p,12);
    float a[]={p[0],p[1]+.94f,p[2]};
    for(int k=-1;k<=1;k++){
        float t=yaw+k*.53f;
        float z[]={p[0]+2.6f*sinf(t),a[1],p[2]+2.6f*cosf(t)};
        if(ray_hit(a,z,NULL,NULL)>0)return b->shelter=1;
    }
    return b->shelter=0;
}
#include "march.inc"
static void bp_look_drive(int i,BotDrive *d){
    BPReact *b=bp_react+i;
    if(d->enemy){b->lookFor=0;return;}
    if(H->frame-b->lookAt>=b->lookFor){bp_scan_run(i,d,b);return;}
    if((d->manual && b->stage!=2) ||
       g_giveOn[i]|| g_gliding[i] || g_reviving[i] || g_placeAt[i] || g_rocketVeh[i] ||
       d->nact || H->frame<d->vaultUntil || H->frame<d->sideUntil)return;
    char *so=player_soldier(H->bots[i]);float yaw;
    if(!so || so!=b->body || player_vehicle(H->bots[i]) || !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return;
    BPScanMove *m=bp_scan_move+i;
    int moving=d->mode==3 && !g_hold[i] && !d->manual && !b->stage;
    int threatened=bp_since_hit(i)<110 || (b->dangerAt && H->frame-b->dangerAt<110);
    if(moving && !threatened){
        /* A distant mark or a footstep behind the formation must not
           override a corner, brake the squad or pull a view through cover. */
        b->lookFor=0;
        if(m->body!=so || m->frame!=H->frame || fabsf(bp_angle(b->bearing-m->goal))>.62f ||
           !d->sprint || fabsf(m->error)>.32f || m->range2<20){bp_scan_run(i,d,b);return;}
        float glance=bp_angle(b->bearing-m->goal);
        float clear,aim=m->goal+fmaxf(-.30f,fminf(.30f,glance));
        if(!bp_open_bearing(i,so,aim,2,&clear))return;
        b->lookFor=15;
        if(H->frame-b->lookAt>=b->lookFor)return;
        if(d->fwd>.95f && fabsf(d->strafe)<.02f && !m->seam){
            d->turn=TURN_SIGN*bp_angle(aim-yaw)*.72f;
            d->fwd=cosf(m->error);d->strafe=bp_strafe_input(sinf(m->error));
        }
        return;
    }
    float want;
    if(!bp_open_bearing(i,so,b->bearing,0,&want)){b->lookFor=0;return;}
    float p[3];
    if(!safe_read(so+OFF_SOLDIER_POS,p,12))return;
    int sheltered=bp_sheltered(i,p,b->bearing);
    unsigned limit=bp_glance_limit(sheltered,bp_since_hit(i),b->lookAt+37u*i);
    if(b->lookFor>limit)b->lookFor=limit;
    if(H->frame-b->lookAt>=b->lookFor)return;
    float error=bp_arc(bp_sight_turn+i,so,H->frame,want,yaw,0);
    BPGaze *s=bp_gaze+i;
    float pe=s->body==so && H->frame-s->frame<=3?b->elevation-s->pitch:0;
    float turn=TURN_SIGN*bpg_motor(bpg_w,error,pe,s->vx,0,s->speed,25,5);
    if(!g_pitchCmdOn[i] && pe!=0){
        g_pitchCmd[i]=PITCH_SIGN*bpg_motor(bpg_w,pe,error,s->vy,0,s->speed,25,12);
        g_pitchCmdOn[i]=1;
    }
    if(d->mode==3 && d->fwd>.9f && !g_hold[i] && !d->manual && !b->stage){
        if(fabsf(error)>.85f || H->frame-b->lookAt>14){b->lookFor=0;return;}
        d->turn=turn*.55f;
        if(fabsf(error)>.44f)d->sprint=0;
        return;
    }
    d->turn=turn;d->sprint=0;
    if(!sheltered && d->mode==3 && d->fwd>.25f && fabsf(error)<.65f)
        d->fwd=fminf(.8f,d->fwd);
    else d->fwd=fabsf(error)>.28f?.19f:0;
    d->strafe=0;
}
static void bp_release_cover(int i){
    BPReact *b=bp_react+i;BotDrive *d=DRIVE(i);
    if(!b->stage)return;
    b->stage=0;b->jump=0;g_inCover[i]=0;
    g_stopNear[i]=0;g_driveTy[i]=NAN;g_pathN[i]=0;
    d->manual=d->mode=d->sprint=0;d->turn=d->fwd=d->strafe=0;
}
static int bp_escape_goal(int i,const float *me,BPReact *b,int known){
    b->covered=0;b->motion=BPE_RUN;
    if(!g_nav || g_navBuilding)return 0;
    float back=atan2f(me[0]-b->source[0],me[2]-b->source[2]);
    int have=0,uncertain=known!=2;
    float best=-1e6f,chosen[10]={0};
    BPEView v={.hp=soldier_health(b->body),.pressure=1,.range=bp_metres(me,b->source),
        .target=known==2?.84f:0,.gap=.08f,.motion=b->speed/6,
        .wait=b->still?(H->frame-b->still)/75.f:0,.progress=.72f};
    if(known)v.start=bpe_shield(me,b->source,uncertain,3);
    if(v.target){
        char *foe=player_soldier(bp_threat[i]);
        if(foe && bp_observe_gap(i,b->body,bp_threat[i],foe))v.gap=1;
        v.progress=bp_unit(.88f-v.hp*.0065f);
    }
    for(int j=0;j<16;j++){
        float a=back+((j+i)&1?1:-1)*(.35f+.39f*((j/2)%4));
        float r=j<8?4.8f:8.5f,p[3];
        if(!nav_snap(g_nav,me[0]+r*sinf(a),me[1],me[2]+r*cosf(a),p) ||
           fabsf(p[1]-me[1])>1.45f)continue;
        float dist=bp_metres(me,p);
        if(dist<2.5f || dist>11 || bp_metres(p,b->source)<bp_metres(me,b->source)-.7f)continue;
        if(!bf_floor_link(me,p))continue;
        float u[10],shield=0;
        if(known)shield=bpe_route(me,p,b->source,v,uncertain,3,u);
        else{v.length=dist;bpe_values(v,u);}
        float score=fmaxf(u[2],u[3])-.045f*fabsf(cosf(a-back)-.55f);
        if(score>best){
            best=score;memcpy(b->goal,p,12);memcpy(chosen,u,sizeof chosen);
            b->covered=shield>.85f;have=1;
        }
        if(b->covered && dist<5.5f && j>=3)break;
    }
    if(have)b->motion=bpe_motion(chosen,v.target?15:12,bpe_roll(i,H->frame));
    return have;
}
static void bp_exit_rescue(int i,char *so,const float *me){
    BPReact *b=bp_react+i;
    BPRescue *run=bp_rescue+i;
    BotDrive *d=DRIVE(i);
    if(b->body!=so)*b=(BPReact){.body=so};
    if(run->known)memcpy(b->source,run->danger,12);
    else for(int k=0;k<3;k++)b->source[k]=2*me[k]-run->start[k];
    if(!bp_escape_goal(i,me,b,run->known)){
        bot_log("policy: rescue_exit medic=%d route=0",i);
        return;
    }
    b->stage=1;b->runAt=H->frame;b->lookFor=b->withdraw=b->anchor=0;
    b->jump=1;memcpy(b->start,me,12);
    g_inCover[i]=1;g_pathN[i]=0;g_pathAt[i]=0;
    d->enemy=NULL;d->manual=d->mode=d->on=1;d->sideUntil=d->backUntil=0;
    d->tx=b->goal[0];d->tz=b->goal[2];g_driveTy[i]=b->goal[1];g_stopNear[i]=.9f;
    bot_log("policy: rescue_exit medic=%d route=1 cover=%d",i,b->covered);
}
static void bp_seek(int i,BPReact *b,const float *me,unsigned duration){
    b->elevation=atan2f(b->source[1]-me[1],fmaxf(4,bp_metres(me,b->source)));
    b->bearing=atan2f(b->source[0]-me[0],b->source[2]-me[2]);
    b->lookAt=H->frame;b->lookFor=duration;b->nextListen=H->frame+duration+30;
}
static void bp_cancel_throw(int i);
static int bp_peek(int i,BPReact *b,const float *me){
    if(!g_nav || g_navBuilding || !b->dangerAt || H->frame-b->dangerAt>165)return 0;
    float x=b->start[0]-me[0], z=b->start[2]-me[2],len=hypotf(x,z);
    if(len<1.5f)return 0;
    float src[3]={b->source[0],b->source[1]+1.3f,b->source[2]};
    BPEView v={.hp=soldier_health(b->body),.pressure=.64f,.start=.85f,.range=bp_metres(me,src),
        .gap=.48f,.target=.47f,.progress=.82f,.wait=.72f};
    float u[10];bpe_values(v,u);
    if(bpe_motion(u+6,15,bpe_roll(i,H->frame+7))==BPE_AIM)return 0;
    for(int k=0;k<7;k++){
        float r=k<4?2.85f:1.6f+.8f*(k-4);
        float a=atan2f(x,z)+(k<4?(k&1?1:-1)*(k<2?1.3f:.76f):0);
        float p[3];
        if(!nav_snap(g_nav,me[0]+r*sinf(a),me[1],me[2]+r*cosf(a),p) ||
           bp_metres(me,p)>3.9f || bp_metres(me,p)<1 || fabsf(p[1]-me[1])>1)continue;
        float eye[3]={p[0],p[1]+1.6f,p[2]};
        if(!bf_floor_link(me,p) || !bf_line_open(eye,src))continue;
        BotDrive *d=DRIVE(i);
        b->stage=3;b->holdAt=H->frame;b->lookFor=0;memcpy(b->goal,p,12);
        d->mode=1;d->tx=p[0];d->tz=p[2];g_stopNear[i]=.55f;g_driveTy[i]=p[1];g_pathN[i]=0;
        bot_log("policy: peek bot=%d",i);
        return 1;
    }
    return 0;
}
/* Score only observable threats. The tactical model cannot select a goal
   through a wall or assume a firing lane exists behind cover. */
static int bp_trade(int i,const float *me,float hp,BPReact *b,int retreat,int burst){
    int team=player_team(H->bots[i]),friends=0,threats=1,aid=0;
    float eye[]={me[0],me[1]+1.5f,me[2]},yaw=0;
    safe_read(b->body+OFF_SOLDIER_YAW,&yaw,4);
    float x=sinf(yaw),z=cosf(yaw);
    int pauses=0;
    for(int j=0;j<bp_walk_count;j++){
        BPWalker *w=bp_walk+j;
        if(w->who==H->bots[i] || fabsf(w->pos[1]-me[1])>3)continue;
        float dist=bp_metres(me,w->pos);
        if(!(dist>0 && dist<23))continue;
        if(w->team==team){
            friends++;
            int k=bot_index(w->who);
            if(k>=0 && (BOT_CLASS(k)&3)==0 && !g_reviving[k])aid=1;
        }else if(w->team==3-team && threats<4 &&
                 (w->pos[0]-me[0])*x+(w->pos[2]-me[2])*z>dist*.5f){
            float p[]={w->pos[0],w->pos[1]+1.2f,w->pos[2]};
            if(!can_see(eye,p,dist) || bf_smoked(eye,p))continue;
            int gap=bp_observe_gap(i,b->body,w->who,w->body);
            if(w->who==bp_threat[i])threats-=gap;
            else threats+=!gap;
            pauses+=gap;
        }
    }
    int wall=bp_sheltered(i,me,atan2f(b->source[0]-me[0],b->source[2]-me[2]));
    float scores[3]={0},range=bp_metres(me,b->source);
    int a=bp_duel_values(hp,friends,threats,range,wall,retreat,aid,bp_aggressive(i),burst,scores);
    BFTempo *m=bf_tempo+i;
    float bold=bf_momentum(m,b->body,H->frame,i,team,hp,burst);
    if(hp>=38 && range>7 && threats<=friends+2){
        scores[0]+=.025f*bold;scores[2]-=.02f*bold;
        a=bf_choose(scores,3,1u|(wall?2u:0)|(retreat?4u:0),-1,.028f,bf_next_choice(m,i,H->frame));
    }
    b->decided=H->frame;
    b->anchor=a==BP_HOLD_ANGLE?H->frame+75:0;
    b->withdraw=a==BP_BREAK_CONTACT;
    if(hp<53 && (b->withdraw || a==BP_HOLD_ANGLE)){
        b->regroup=H->frame+360;
        bf_request(i,b->body,ORD_NEED_MEDIC);
    }
    bot_log("policy: trade b=%d hp=%.0f support=%d pressure=%d cover=%d exit=%d action=%d gaps=%d",
            i,hp,friends,threats,wall,retreat,a,pauses);
    return a;
}
static void bp_cover_tick(int i,const float *me,float hp,int hit,int onPanel){
    BPReact *b=bp_react+i; BotDrive *d=DRIVE(i); char *pl=H->bots[i];
    unsigned f=H->frame;
    if(onPanel||g_gliding[i]||g_boardUntil[i]){bp_release_cover(i);return;}
    unsigned lastDamage=bp_since_hit(i);
    int burst=hit || lastDamage<95;
    int reconsider=!hit && !b->stage && hp<48 && d->enemy && !d->manual && !g_reviving[i] &&
        !g_giveOn[i] && !g_placeAt[i] && !g_nadeAt[i] && !g_rocketVeh[i] &&
        bp_since_hit(i)<230 && f-b->decided>=65 && f>=b->avoidAfter;
    if(hit || reconsider){
        if(hit)g_hitAt[i]=f;
        b->lookFor=0;
        if(g_reviving[i])return; /* Resolve urgency in the paddle controller. */
        if(g_rocketVeh[i])end_rocket(i,"under fire");
        if(g_nadeAt[i])bp_cancel_throw(i);
        if(g_placeAt[i]||g_giveOn[i]){
            g_giveOn[i]=0;g_placeAt[i]=0;d->nact=d->aimOn=d->mode=0;
            g_inject[i].hash[0]=IN_PRIMARY;g_inject[i].val[0]=1;g_inject[i].n=1;d->swapAt=f;
        }
        if(d->manual && !b->stage)return;
        if(b->stage==1 && f-b->runAt<(b->covered?65:36))return;
        if(!b->stage && b->decided && f-b->decided<20 && hp>=35)return;
        char *sh=NULL;
        b->cue=bpe_locate(i,me,b,&sh);
        int known=b->cue!=0;
        if(reconsider && !known)return;
        if(!known){
            float yaw=0;safe_read(b->body+OFF_SOLDIER_YAW,&yaw,4);
            b->source[0]=me[0]-sinf(yaw)*8;b->source[1]=me[1];b->source[2]=me[2]-cosf(yaw)*8;
        }
        if(hit){
            bp_threat[i]=sh && !player_vehicle(sh)?sh:NULL;bp_owner[i]=b->body;bp_hit_time[i]=GetTickCount();
        }
        int found=0,plan=-1;
        float evade=0;
#ifdef BF_FIELD
        if(known && !b->stage && bp_metres(me,b->source)>16)evade=bp_disengage(i);
#endif
        if(known && !b->stage && (hp<75 || burst || evade>.42f) && f>=b->avoidAfter){
            found=bp_escape_goal(i,me,b,sh && sh==bp_threat[i]?2:1);
            plan=bp_trade(i,me,hp,b,found && b->covered,burst);
            if(found){
                float aimTime=sh && d->enemy==sh?(f-g_fightStart[i])/90.f:0;
                float wait=b->still?(f-b->still)/65.f:0;
                int counter=sh && plan!=BP_BREAK_CONTACT && f>=d->reloadUntil && hp>42;
                float x[]={bp_metres(me,b->source)/85,0,0,b->speed/6,.5f,sh?.85f:.19f,0,
                    lastDamage<55?1:hp<40?.89f:.63f,fmaxf(wait,.65f*bp_unit(aimTime)),hp/100,
                    bp_sheltered(i,me,atan2f(b->source[0]-me[0],b->source[2]-me[2])),
                    counter?(b->covered?.40f:.23f):b->covered?.86f:.72f};
                float u[6];bpz_scores(x,u);
                unsigned mask=8;
                if(sh && hp>32 && f>=d->reloadUntil){
                    mask|=2;
                    if(!g_prone[i] && f>=d->jumpUntil)mask|=1;
                }
                if(f>=d->jumpUntil && (!b->lastJump || f-b->lastJump>122) &&
                   bp_metres(me,b->goal)>4 && f>=d->reloadUntil)mask|=4;
                u[b->motion==BPE_WEAVE?4:b->motion==BPE_RUN?5:3]+=.07f;
                for(int j=2;j<6;j++)u[j]*=.68f;
                int dodge=bpe_motion(u+2,mask,bpe_roll(i,f+441));
                b->duckUntil=dodge==BPZ_DUCK?f+17:0;
                b->shiftUntil=dodge==BPZ_SHIFT?f+21:0;
                b->motion=dodge==BPZ_JUMP?BPE_WEAVE:dodge==BPZ_RUN?BPE_RUN:BPE_SLIDE;
                if(bpg_trial)bot_log("zone: avoid b=%d choice=%d wait=%.2f cover=%d",i,dodge,x[8],b->covered);
            }
            if(found && b->motion>=BPE_RUN)plan=BP_BREAK_CONTACT;
            if(evade>0 && found && b->covered &&
               (bf_mix(i*757u+f/60)%1000)<1000*evade){
                b->motion=BPE_RUN;
                b->withdraw=1;plan=BP_BREAK_CONTACT;
            }
            if(found && sh && b->motion==BPE_SLIDE && hp>32 && f>=d->reloadUntil){
                b->withdraw=0;
                if(!d->enemy)g_fightStart[i]=f;
                d->enemy=sh;d->seenAt=f;d->sprint=0;
                plan=BP_CONTEST_LANE;
            }
            if(found && b->motion==BPE_SLIDE && plan!=BP_BREAK_CONTACT){
                b->nextStep=0;b->anchor=0;
            }
            if(bpg_trial)bot_log("exposure: b=%d cue=%d visible=%d exit=%d cover=%d move=%d hp=%.0f",i,b->cue,!!sh,found,b->covered,b->motion,hp);
            if(plan!=BP_BREAK_CONTACT && (plan==BP_HOLD_ANGLE || d->enemy)){
                if(plan==BP_HOLD_ANGLE)bp_seek(i,b,me,30);
                return;
            }
        }
        /* Keep fighting a visible close attacker instead of breaking contact
           on the first hit. Standard weapon, LOS and aim gates still apply. */
        if(plan!=BP_BREAK_CONTACT && !b->stage && bp_threat[i] && bp_stand_ground(hp,bp_metres(me,b->source),
           f>=d->reloadUntil && !d->manual,d->enemy==sh)){
            float from[3]={me[0],me[1]+1.6f,me[2]};
            float to[3]={b->source[0],b->source[1]+1.2f,b->source[2]};
            if(can_see(from,to,bp_metres(from,to))){
                if(!d->enemy)g_fightStart[i]=f;
                d->enemy=sh;d->seenAt=f;d->sprint=0;
                return;
            }
        }
        if(f>=b->avoidAfter || b->stage>=2){
            bp_release_cover(i);
            if(plan<0)b->withdraw=0;
            if(found || (plan<0 && bp_escape_goal(i,me,b,known))){
                b->stage=1;b->runAt=f;memcpy(b->start,me,12);
                b->avoidAfter=f+(b->covered?71:35);
                b->jump=b->motion==BPE_WEAVE;b->nextStep=f+4;b->stepUntil=0;
                g_inCover[i]=1;g_prone[i]=0;g_aimPtOn[i]=0;g_pathN[i]=0;
                d->enemy=NULL;d->aimOn=d->nact=0;d->aimAt[0]=0;d->manual=d->mode=d->on=1;
                d->tx=b->goal[0];d->tz=b->goal[2];g_driveTy[i]=b->goal[1];g_stopNear[i]=.9f;
                d->sideUntil=d->backUntil=0;
                bot_log("policy: dodge bot=%d hp=%.0f cover=%d distance=%.1f",i,hp,b->covered,bp_metres(me,b->goal));
                return;
            }
        }
        if(!b->stage)bp_seek(i,b,me,72);
    }
    if(!b->stage)return;
    float dist=bp_metres(me,b->goal);
    unsigned limit=bp_metres(b->goal,b->start)>6.f?148:116;
    if(b->stage==1 && (dist<1.1f || !d->mode || f-b->runAt>limit)){
        b->stage=2;b->holdAt=f;d->mode=d->sprint=0;d->turn=d->fwd=d->strafe=0;
        bp_seek(i,b,me,75);
    }
    if(b->stage==2 && b->withdraw && b->covered && dist<1.7f && hp<65 && f<b->regroup && f-b->holdAt<88){
        if((f-b->holdAt)%24==0){
            float from[]={b->source[0],b->source[1]+1.55f,b->source[2]};
            float to[]={me[0],me[1]+1.25f,me[2]};
            if(can_see(from,to,bp_metres(from,to)))b->covered=0;
        }
        if(b->covered)return;
    }
    if(b->stage==2 && f-b->holdAt>=(b->covered && dist<1.7f?(hp<40?58:27):5)){
        if(b->covered && dist<1.7f && hp>=30 && f-g_hitAt[i]>=32 && bp_peek(i,b,me))return;
        bp_release_cover(i);bp_seek(i,b,me,72);
        bot_log("policy: seek bot=%d cover=%d arrived=%d",i,b->covered,dist<1.7f);
    }
    if(b->stage==3 && (dist<.75f || !d->mode || f-b->holdAt>=56)){
        bp_release_cover(i);bp_seek(i,b,me,72);
    }
}
