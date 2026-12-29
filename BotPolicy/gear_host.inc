static int bp_ff_off(void);
static int bf_line_open(const float *,const float *);
static int bp_relax_splash(int i,int rocket){
#ifdef BF_FIELD
    /* Team damage and flash impairment are different effects. */
    if(!rocket && bf_grenade[i]==BF_FLASH)return 0;
#else
    (void)i;(void)rocket;
#endif
    return bp_ff_off()==1;
}
/* Shared by launchers and throws. Check living teammates at release. */
static int bp_clear_allies(int i,const float *me,const float *goal,int rocket){
    char *all[128];int n=all_players(all,128),team=player_team(H->bots[i]);
    if(team<1 || team>2 || n<=0||n>128||!isfinite(bp_metres(me,goal)))return 0;
    int off=bp_relax_splash(i,rocket);
    for(int k=0;k<n;k++){
        if(all[k]==H->bots[i] || player_team(all[k])!=team)continue;
        char *so=player_soldier(all[k]); float p[3];
        if(!so)continue;
        if(!safe_read(so+OFF_SOLDIER_POS,p,12))return 0;
        p[1]+=1;
        if(bp_blast_block(me,goal,p,rocket,off))return 0;
    }
    return 1;
}
static int bp_rocket_clear(int i,const float *eye,const float *aim,float yaw,float pitch){
    float d=hypotf(aim[0]-eye[0],aim[2]-eye[2]);
    if(!isfinite(d+yaw+pitch) || fabsf(pitch)>1.55f || d<.05f ||
       !(bp_metres(eye,aim)>=11.f))return 0;
    float dx=sinf(yaw),dy=tanf(pitch*PITCH_UP),dz=cosf(yaw);
    float live[]={eye[0]+dx*d,eye[1]+dy*d,eye[2]+dz*d};
    float reach=fminf(d,6.f/hypotf(1.f,dy));
    float muzzle[]={eye[0],eye[1]-.13f,eye[2]};
    float end[]={muzzle[0]+dx*reach,muzzle[1]+dy*reach,muzzle[2]+dz*reach};
    /* The launcher allows a small angular error. Recheck that line as well
       as the lead point, including solid cover right at the barrel. */
    return bf_line_open(muzzle,end) && bp_clear_allies(i,eye,aim,1) &&
        (bp_metres(live,aim)<.001f || bp_clear_allies(i,eye,live,1));
}
static int bf_throw_clear(int i,const float *a,const float *p){
#ifdef BF_FIELD
    if(bf_grenade[i]==BF_SMOKE || bf_grenade[i]==BF_FLARE){
        float t[3]={p[0],p[1]+1.f,p[2]};
        int team=player_team(H->bots[i]);
        for(int k=0;k<bp_walk_count;k++){
            BPWalker *w=bp_walk+k;
            if(w->team==team && w->who!=H->bots[i] && bp_metres(a,w->pos)<4 &&
                bf_lane(a,t,w->pos))return 0;
        }
        return 1;
    }
#endif
    return bp_clear_allies(i,a,p,0);
}
static unsigned bp_throw_after[MAX_BOTS],bp_team_throw[3];
#ifdef BF_FIELD
static unsigned bp_smoke_sent[MAX_BOTS];
#endif
static float bp_throw_pos[MAX_BOTS][3],bp_team_pos[3][3];
static int bp_frag[MAX_BOTS],bp_toss_team[MAX_BOTS];
static BPToss bp_tosses[MAX_BOTS];
static float bp_intended[MAX_BOTS][3];
static void bp_cancel_throw(int i){
    BotDrive *d=DRIVE(i);
#ifdef BF_FIELD
    if(!bp_smoke_sent[i])bf_screens[i].end=0;
#endif
    g_nadeAt[i]=0;d->nact=d->manual=d->aimOn=0;g_aimPtOn[i]=0;
    bp_throw_after[i]=H->frame+240;
}
static int bp_start_throw(int i,const float *me,const float *goal,int infantry){
    BotDrive *d=DRIVE(i);unsigned f=H->frame;
    int team=player_team(H->bots[i]);
#ifdef BF_FIELD
    int kind=bf_grenade[i],stock,reserve;
    if(!kind || (!infantry && kind!=BF_FRAG) ||
       (kind==BF_SMOKE && (bf_near_cloud(team,goal) || bf_screen_reserved(team,goal))))return 0;
    if(bf_stock(player_soldier(H->bots[i]),6,&stock,&reserve) && stock+reserve==0)return 0;
#endif
    float dist=bp_metres(me,goal);
    if(team<1||team>2 || f<bp_throw_after[i] || bp_since_hit(i)<105 ||
       d->manual || g_giveOn[i] || g_placeAt[i] || g_reviving[i] || g_gliding[i] ||
       g_rocketVeh[i] || f<d->reloadUntil || f<d->jumpUntil || g_prone[i] ||
       !bp_throw_ok(dist,goal[1]-me[1],g_nadeLife[i],1,1))return 0;
    if(bp_team_throw[team] && f-bp_team_throw[team]<270 && bp_metres(goal,bp_team_pos[team])<13)return 0;
    float from[3]={me[0],me[1]+1.5f,me[2]},to[3]={goal[0],goal[1]+1.f,goal[2]};
    if(!can_see(from,to,bp_metres(from,to)) || !bf_throw_clear(i,from,goal))return 0;
    float motion=0,swing=0,dx=goal[0]-me[0],dz=goal[2]-me[2],span=hypotf(dx,dz);
    for(int k=0;k<bp_walk_count;k++)if(bp_walk[k].who==H->bots[i]){
        motion=bp_walk[k].motion;swing=fmaxf(bp_walk[k].swing,bp_unit(fabsf(bp_angle(atan2f(dx,dz)-bp_walk[k].yaw))/1.3f));break;
    }
    BPView v={.personality=i+1,.target=(uintptr_t)H->bots[i]};
    BPToss t=bp_toss(dist,motion,swing,bp_draw(&v,f+49),bp_draw(&v,f+97));
    float offset[3]={goal[0]+(dz*t.side+dx*t.depth)/span,goal[1],goal[2]+(dz*t.depth-dx*t.side)/span};
    float planned=bp_metres(me,offset);
    float landing[]={offset[0],offset[1]+1.f,offset[2]};
    if(!(planned>=9 && planned<=29) || !bf_throw_clear(i,from,offset) ||
       !can_see(from,landing,bp_metres(from,landing)))return 0;
    bp_tosses[i]=t;bp_toss_team[i]=team;memcpy(bp_intended[i],goal,12);
#ifdef BF_FIELD
    bp_smoke_sent[i]=0;
    if(kind==BF_SMOKE){
        bf_screens[i]=(BFArea){.start=f,.end=f+112,.team=team,.kind=kind};
        memcpy(bf_screens[i].p,goal,12);
    }else
#endif
    {bp_team_throw[team]=f;memcpy(bp_team_pos[team],goal,12);}
    memcpy(bp_throw_pos[i],offset,12);bp_frag[i]=infantry;
    g_nadeAt[i]=f;d->enemy=NULL;d->on=d->manual=d->aimOn=1;d->nact=d->mode=d->sprint=0;
    d->fwd=d->strafe=0;d->aimAt[0]=0;
    g_aimPtOn[i]=1;memcpy(g_aimPt[i],offset,12);g_aimPt[i][1]+=planned*.08f+t.depth*.22f;
    return 1;
}
#ifdef BF_FIELD
static int bp_has_screen(int i){return bf_grenade[i]==BF_SMOKE && g_nadeLife[i]<2;}
static void bp_stop_screen(int i){
    if(!bp_screening[i])return;
    if(g_nadeAt[i]==bp_screening[i])bp_cancel_throw(i);
    bp_screening[i]=0;
}
static int bp_start_screen(int i,const float *me,Downed *e,const BPRescue *run){
    if(!bp_has_screen(i) || !g_nav || g_navBuilding || g_nadeAt[i] ||
       bf_near_cloud(e->team,e->pos))return 0;
    float x=run->danger[0]-e->pos[0],z=run->danger[2]-e->pos[2],r=hypotf(x,z);
    if(!(r>4))return 0;
    float goal[3],gx=e->pos[0]+x*3.8f/r,gz=e->pos[2]+z*3.8f/r;
    if(!nav_snap(g_nav,gx,e->pos[1],gz,goal) || fabsf(goal[1]-e->pos[1])>1.2f ||
       hypotf(goal[0]-gx,goal[2]-gz)>2 || !bp_start_throw(i,me,goal,1))return 0;
    bp_screening[i]=H->frame;
    bot_log("policy: rescue_smoke medic=%d target=%d",i,bot_index(e->player));
    return 1;
}
#endif
static void bp_finish_throw(int i,char *so,const float *me){
    unsigned age=H->frame-g_nadeAt[i];BotDrive *d=DRIVE(i);
#ifdef BF_FIELD
    if(bp_smoke_sent[i]){
        /* Preserve the 15-frame input pulse and post-release cooldown.
           A retry can never issue a second grenade command. */
        age=30+(H->frame-bp_smoke_sent[i]);
        if(age==30)return;
    }else if(bf_grenade[i]==BF_SMOKE && !bp_screening[i]){
        if(age<18 || (age<42 && age%6))return;
        float *pt=bp_throw_pos[i],yaw,pitch;
        if(!safe_read(so+OFF_SOLDIER_YAW,&yaw,4)||!safe_read(so+OFF_SOLDIER_PITCH,&pitch,4)){
            bp_cancel_throw(i);return;
        }
        int aligned=bf_toss_ready(age,bp_angle(atan2f(pt[0]-me[0],pt[2]-me[2])-yaw),
            atan2f(g_aimPt[i][1]+.2f-me[1]-1.6f,hypotf(pt[0]-me[0],pt[2]-me[2]))-pitch);
        if(aligned<0){bp_cancel_throw(i);return;}
        if(!aligned)return;
        age=30;
    }
#endif
    if(age<30)return;
    if(age==30){
        float *pt=bp_throw_pos[i],yaw,pitch,dx=pt[0]-me[0],dz=pt[2]-me[2];
        float from[3]={me[0],me[1]+1.5f,me[2]},to[3]={pt[0],pt[1]+1.f,pt[2]};
        float arc[3]={me[0]+dx*.20f,me[1]+1.9f,me[2]+dz*.20f};
        float planned=bp_metres(me,pt);
        if(player_team(H->bots[i])!=bp_toss_team[i] ||
           !safe_read(so+OFF_SOLDIER_YAW,&yaw,4)||!safe_read(so+OFF_SOLDIER_PITCH,&pitch,4)||
           !isfinite(yaw+pitch) || !(planned>=9 && planned<=29) ||
           fabsf(bp_angle(atan2f(dx,dz)-yaw))>.26f ||
           fabsf(atan2f(g_aimPt[i][1]+.2f-me[1]-1.6f,hypotf(dx,dz))-pitch)>.23f ||
           !bp_throw_ok(bp_metres(me,bp_intended[i]),me[1]-pt[1],g_nadeLife[i],can_see(from,to,bp_metres(from,to)),bp_since_hit(i)>90) ||
           !bf_throw_clear(i,from,bp_intended[i]) ||
           !bf_line_open(from,arc) || !bf_throw_clear(i,from,pt)){
            bp_cancel_throw(i);return;
        }
        /* The turn tolerance permits a release before perfect alignment.
           Check the actual azimuth at the sampled range, too. */
        float r=hypotf(dx,dz);
        float lane[]={me[0]+sinf(yaw)*r,pt[1],me[2]+cosf(yaw)*r};
        if(bp_metres(lane,pt)>.05f){
            float exitPt[]={me[0]+(lane[0]-me[0])*.2f,arc[1],me[2]+(lane[2]-me[2])*.2f};
            if(!bf_line_open(from,exitPt) || !bf_throw_clear(i,from,lane)){
                bp_cancel_throw(i);return;
            }
        }
        g_nadeLife[i]++;d->nact=1;d->act[0]=ACT_GRENADE;
#ifdef BF_FIELD
        if(bf_grenade[i]==BF_SMOKE){
            bp_smoke_sent[i]=H->frame;
            /* bf_verify_use polls every six frames up to 80 frames after
               the input. Reserve through the last poll even for late aim. */
            bf_screens[i].end=H->frame+86;
#ifdef BP_NAV_RECORD
            bot_log("screen: aligned b=%d frame=%u age=%u",i,H->frame,H->frame-g_nadeAt[i]);
#endif
        }
        bf_area(i,pt);
        if(bp_screening[i]){
            bp_screen_until[i]=H->frame+135;
            bot_log("policy: rescue_smoke_input medic=%d",i);
        }
#endif
        BPToss t=bp_tosses[i];
        bot_log("policy: throw bot=%d type=%s dist=%.1f error=%d side=%.2f depth=%.2f",i,bp_frag[i]?"infantry":"vehicle",hypotf(dx,dz),t.miss,t.side,t.depth);
    }
    if(age>=45)d->nact=0;
    if(age>=85){bp_cancel_throw(i);bp_throw_after[i]=H->frame+540;}
}
static int bp_group_throw(int i,char *so,const float *me){
    BotDrive *d=DRIVE(i);
#ifdef BF_FIELD
    if(!bf_grenade[i] || bf_grenade[i]==BF_SMOKE || bf_grenade[i]==BF_FLARE)return 0;
#endif
    if(!d->enemy || H->frame-d->seenAt>16 || g_nadeLife[i]>=2 || H->frame<bp_throw_after[i] ||
        player_vehicle(d->enemy) || player_team(d->enemy)!=3-player_team(H->bots[i]))return 0;
    char *body=player_soldier(d->enemy);float p[3],yaw;
    if(!body || !safe_read(body+OFF_SOLDIER_POS,p,12)||!safe_read(so+OFF_SOLDIER_YAW,&yaw,4))return 0;
    float distance=bp_metres(me,p);
    if(!isfinite(distance+yaw) || distance<10||distance>26 ||
       fabsf(bp_angle(atan2f(p[0]-me[0],p[2]-me[2])-yaw))>.40f)return 0;
    float eye[3]={me[0],me[1]+1.6f,me[2]};
#ifdef BF_FIELD
    if(bf_smoked(eye,p))return 0;
#endif
    int grouped=0,holding=0;
    for(int k=0;k<bp_walk_count;k++){
        BPWalker *w=bp_walk+k;
        if(w->team!=player_team(d->enemy))continue;
        if(w->body==body){holding=w->speed<1.6f;continue;}
        if(bp_metres(p,w->pos)>5.5f || fabsf(w->pos[1]-p[1])>2.4f)continue;
        float q[3]={w->pos[0],w->pos[1]+1.2f,w->pos[2]};
#ifdef BF_FIELD
        if(bf_smoked(eye,q))continue;
#endif
        if(can_see(eye,q,bp_metres(eye,q)) && ++grouped>=2)break;
    }
    unsigned roll=(H->frame/30*37+i*17)%100;
#ifdef BF_FIELD
    if(bf_grenade[i]==BF_FIRE && holding && roll<54)return bp_start_throw(i,me,p,1);
    if(bf_grenade[i]==BF_FLASH && distance<20 && roll<38)return bp_start_throw(i,me,p,1);
#endif
    if(!grouped && !(holding && bp_bots[i].target==(uintptr_t)body &&
        GetTickCount()-bp_bots[i].first>1250))return 0;
    return roll<bp_group_chance(grouped,bp_relax_splash(i,0)) && bp_start_throw(i,me,p,1);
}
