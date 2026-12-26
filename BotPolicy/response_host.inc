/* Movement snapshots only. Sound can rotate a listener but cannot assign a target. */
typedef struct {char *who,*body;float pos[3],speed,yaw,motion,swing;int team,pose;} BPWalker;
static BPWalker bp_walk[128];
static int bp_walk_count;
typedef struct {
    char *body;
    unsigned lookAt,lookFor,nextListen,runAt,avoidAfter,holdAt,lastJump,report;
    int stage,jump,covered;
    float bearing,goal[3],source[3],start[3];
} BPReact;
static BPReact bp_react[MAX_BOTS];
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
            w.motion=fmaxf(old->motion*.78f,bp_unit(w.speed/6.2f));
            w.swing=fmaxf(old->swing*.78f,bp_unit(fabsf(bp_angle(w.yaw-old->yaw))/.85f));
            break;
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
    float yaw,best=0,bearing=0,range=0,speed=0;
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
    }
    if(!best)return;
    b->bearing=bearing+((int)((i*31u+H->frame/12)%13)-6)*(blocked?.067f:.029f);
    bf_sound(i,so,me,b->bearing,range);
    b->lookAt=H->frame+7+i%8;b->lookFor=46;b->nextListen=H->frame+115+i%40;
    if(H->frame-b->report>480){
        bot_log("policy: steps bot=%d speed=%.1f dist=%.1f blocked=%d",i,speed,range,blocked);
        b->report=H->frame;
    }
}
static void bp_look_drive(int i,BotDrive *d){
    BPReact *b=bp_react+i;
    if(d->enemy){b->lookFor=0;return;}
    if(b->stage==1 && b->jump && d->sprint && d->mode==1 && d->fwd>.9f &&
       H->frame>=d->vaultUntil && H->frame>=d->jumpUntil && H->frame>=d->sideUntil &&
       bp_escape_jump(1,hypotf(b->start[0]-d->tx,b->start[2]-d->tz),H->frame-b->runAt,b->jump-1)){
        d->jumpStart=H->frame;d->jumpUntil=H->frame+5;b->lastJump=H->frame;b->jump=0;
        bp_hand[i].jump_at=GetTickCount();bp_hand[i].jumped=1;
        bot_log("policy: dodge jump bot=%d",i);
    }
    if(H->frame-b->lookAt>=b->lookFor || (d->manual && b->stage!=2) ||
       g_giveOn[i]|| g_gliding[i] || g_reviving[i] || g_placeAt[i] || g_rocketVeh[i] ||
       d->nact || H->frame<d->vaultUntil || H->frame<d->sideUntil)return;
    char *so=player_soldier(H->bots[i]);float yaw;
    if(!so || so!=b->body || player_vehicle(H->bots[i]) || !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return;
    float want;
    if(!bp_open_bearing(i,so,b->bearing,0,&want)){b->lookFor=0;return;}
    float error=bp_arc(bp_sight_turn+i,so,H->frame,want,yaw,0);
    d->turn=fmaxf(-1,fminf(1,TURN_SIGN*error*.92f));d->sprint=0;
    d->fwd=fabsf(error)>.28f?.19f:0;d->strafe=0;
}
static void bp_release_cover(int i){
    BPReact *b=bp_react+i;BotDrive *d=DRIVE(i);
    if(!b->stage)return;
    b->stage=0;b->jump=0;g_inCover[i]=0;
    g_stopNear[i]=0;g_driveTy[i]=NAN;g_pathN[i]=0;
    d->manual=d->mode=d->sprint=0;d->turn=d->fwd=d->strafe=0;
}
static int bp_escape_goal(int i,const float *me,BPReact *b,int known){
    if(!g_nav || g_navBuilding)return 0;
    float back=atan2f(me[0]-b->source[0],me[2]-b->source[2]);
    int have=0;
    float best=1e6f;
    for(int j=0;j<16;j++){
        float a=back+((j+i)&1?1:-1)*(.35f+.39f*((j/2)%4));
        float r=j<8?4.8f:8.5f,p[3];
        if(!nav_snap(g_nav,me[0]+r*sinf(a),me[1],me[2]+r*cosf(a),p) ||
           fabsf(p[1]-me[1])>1.45f)continue;
        float dist=bp_metres(me,p);
        if(dist<2.5f || dist>11 || bp_metres(p,b->source)<bp_metres(me,b->source)-.7f)continue;
        float from[3]={me[0],me[1]+1,me[2]},to[3]={p[0],p[1]+1,p[2]};
        if(!can_see(from,to,dist))continue;
        float eye[3]={b->source[0],b->source[1]+1.6f,b->source[2]};
        int hidden=known && !can_see(eye,to,bp_metres(eye,to));
        to[1]+=.6f;
        hidden=hidden && !can_see(eye,to,bp_metres(eye,to));
        float score=hidden?dist:(20+fabsf(dist-6.5f)+fabsf(cosf(a-back)-.55f)*3);
        if(score<best){best=score;memcpy(b->goal,p,12);b->covered=hidden;have=1;}
        if(hidden && dist<5.5f)break;
    }
    return have;
}
static void bp_seek(int i,BPReact *b,const float *me,unsigned duration){
    b->bearing=atan2f(b->source[0]-me[0],b->source[2]-me[2]);
    b->lookAt=H->frame;b->lookFor=duration;b->nextListen=H->frame+duration+30;
}
static void bp_cancel_throw(int i);
static int bp_peek(int i,BPReact *b,const float *me){
    if(!g_nav || g_navBuilding || !bp_threat[i])return 0;
    float x=b->start[0]-me[0], z=b->start[2]-me[2],len=hypotf(x,z);
    if(len<1.5f)return 0;
    float src[3]={b->source[0],b->source[1]+1.3f,b->source[2]};
    for(float r=1.6f;r<=3.3f;r+=.8f){
        float p[3];
        if(!nav_snap(g_nav,me[0]+x*r/len,me[1],me[2]+z*r/len,p) ||
           bp_metres(me,p)>3.9f || bp_metres(me,p)<1 || fabsf(p[1]-me[1])>1)continue;
        float eye[3]={p[0],p[1]+1.6f,p[2]},start[3]={me[0],me[1]+1.6f,me[2]};
        if(!can_see(start,eye,bp_metres(start,eye)) || !can_see(eye,src,bp_metres(eye,src)))continue;
        BotDrive *d=DRIVE(i);
        b->stage=3;b->holdAt=H->frame;b->lookFor=0;memcpy(b->goal,p,12);
        d->mode=1;d->tx=p[0];d->tz=p[2];g_stopNear[i]=.55f;g_driveTy[i]=p[1];g_pathN[i]=0;
        bot_log("policy: peek bot=%d",i);
        return 1;
    }
    return 0;
}
static void bp_cover_tick(int i,const float *me,float hp,int hit,int onPanel){
    BPReact *b=bp_react+i; BotDrive *d=DRIVE(i); char *pl=H->bots[i];
    unsigned f=H->frame;
    if(onPanel||g_gliding[i]||g_boardUntil[i]){bp_release_cover(i);return;}
    if(hit){
        g_hitAt[i]=f;b->lookFor=0;
        if(g_reviving[i])end_revive(i,"under fire");
        if(g_rocketVeh[i])end_rocket(i,"under fire");
        if(g_nadeAt[i])bp_cancel_throw(i);
        if(g_placeAt[i]||g_giveOn[i]){
            g_giveOn[i]=0;g_placeAt[i]=0;d->nact=d->aimOn=d->mode=0;
            g_inject[i].hash[0]=IN_PRIMARY;g_inject[i].val[0]=1;g_inject[i].n=1;d->swapAt=f;
        }
        if(d->manual && !b->stage)return;
        char *sh=who_hit(i,me);
        char *ss=sh && player_team(sh)==3-player_team(pl)?player_soldier(sh):NULL;
        int known=ss && safe_read(ss+OFF_SOLDIER_POS,b->source,12) && isfinite(bp_metres(me,b->source));
        if(!known){
            float yaw=0;safe_read(b->body+OFF_SOLDIER_YAW,&yaw,4);
            b->source[0]=me[0]-sinf(yaw)*8;b->source[1]=me[1];b->source[2]=me[2]-cosf(yaw)*8;
        }
        bp_threat[i]=known && !player_vehicle(sh)?sh:NULL;bp_owner[i]=b->body;bp_hit_time[i]=GetTickCount();
        /* Keep fighting a visible close attacker instead of breaking contact
           on the first hit. Standard weapon, LOS and aim gates still apply. */
        if(!b->stage && bp_threat[i] && bp_stand_ground(hp,bp_metres(me,b->source),
           f>=d->reloadUntil && !d->manual,d->enemy==sh)){
            float from[3]={me[0],me[1]+1.6f,me[2]};
            float to[3]={b->source[0],b->source[1]+1.2f,b->source[2]};
            if(can_see(from,to,bp_metres(from,to))){
                if(!d->enemy)g_fightStart[i]=f;
                d->enemy=sh;d->seenAt=f;d->sprint=0;
                return;
            }
        }
        if(b->stage==1 && f-b->runAt<75)return;
        if(f>=b->avoidAfter || b->stage>=2){
            bp_release_cover(i);
            b->avoidAfter=f+155+i%37;
            if(bp_escape_goal(i,me,b,known)){
                b->stage=1;b->runAt=f;memcpy(b->start,me,12);
                b->jump=(!b->lastJump||f-b->lastJump>390) && (!bp_hand[i].jumped || GetTickCount()-bp_hand[i].jump_at>6500)?1+(i*37u+f)%100:0;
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
    if(b->stage==2 && f-b->holdAt>=(b->covered && dist<1.7f?(hp<40?58:27):5)){
        if(b->covered && dist<1.7f && hp>=30 && f-g_hitAt[i]>=32 && bp_peek(i,b,me))return;
        bp_release_cover(i);bp_seek(i,b,me,72);
        bot_log("policy: seek bot=%d cover=%d arrived=%d",i,b->covered,dist<1.7f);
    }
    if(b->stage==3 && (dist<.75f || !d->mode || f-b->holdAt>=56)){
        bp_release_cover(i);bp_seek(i,b,me,72);
    }
}
