/* Short-lived movement intents. Do not take over targets or triggers. */
static int bpe_side(const float *p,float yaw,float forward,float side,float *q){
    float x=sinf(yaw),z=cosf(yaw);
    float desired[]={p[0]+forward*x+side*z,p[1],p[2]+forward*z-side*x};
    if(!nav_snap(g_nav,desired[0],p[1],desired[2],q) ||
       bp_metres(q,desired)>1.28f || fabsf(q[1]-p[1])>.72f)return 0;
    return bf_floor_link(p,desired) && bf_floor_link(p,q);
}
static void bp_cross_drive(int i,BotDrive *d){
    unsigned f=H->frame;
#ifdef BP_JOBS
    if(!d->enemy && bpl_state[i].n && bpl_state[i].seen==f)return;
#endif
    BPReact *b=bp_react+i;
    int escape=b->stage==1;
    if(!g_brain || !b->body || !g_nav || g_navBuilding || g_passive[i] ||
       (d->manual && !escape) || b->stage>1 || g_gliding[i] || g_prone[i] ||
       g_giveOn[i] || g_placeAt[i] || g_reviving[i] || g_boardUntil[i] ||
       g_rocketVeh[i] || g_nadeAt[i] || g_repVeh[i] || g_hideVeh[i] || g_inject[i].n ||
       f<d->reloadUntil || f<d->vaultUntil || f<d->sideUntil || f<d->backUntil ||
       bf_exiting(i) || (bpr_walk[i].active && f-bpr_walk[i].active<15))return;
    BPOpen *o=bp_open+i;
    BFIntel *intel=bf_info+i;
    int fight=d->enemy && o->body==b->body && f-o->at<28;
    int suppress=!d->enemy && intel->life==b->body && f<intel->expire;
    int peek=!d->enemy && !suppress && intel->life==b->body && f<b->probeUntil &&
        bf_usable(f,intel->at,intel->source);
    int edge=suppress || peek;
    int attack=fight || edge;
    if(fight && f<b->duckUntil && f>=d->jumpUntil){
        g_fightCrouch[i]=1;d->sprint=0;
        d->fwd*=.54f;d->strafe*=.72f;
        return;
    }
    if(d->enemy && (!fight || o->foe!=player_soldier(d->enemy) ||
       (o->action && f-o->first<96)))return;
    if(!attack && !escape && (d->mode!=3 || g_hold[i] || d->fwd<.83f || d->aimOn || d->nact))return;
    if(f<b->nextStep && f>=b->stepUntil && !peek)return;
    if(!attack && !escape && f>=b->nextStep && (!b->dangerAt || f-b->dangerAt>=150) &&
       (!bp_team[i].reported || f-bp_team[i].reported>=168) && b->lastJump && f-b->lastJump<335){
        return;
    }
    char *so=player_soldier(H->bots[i]);
    float yaw,p[3];
    if(!so || b->body!=so || player_vehicle(H->bots[i]) ||
       !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw) ||
       !safe_read(so+OFF_SOLDIER_POS,p,12) || !sane_pos(p))return;
    float remaining=hypotf(d->tx-p[0],d->tz-p[2]);
    if(peek){
        float eye[]={p[0],p[1]+bf_eye_height(so),p[2]};
        float offset=bp_angle(atan2f(b->probePoint[0]-p[0],b->probePoint[2]-p[2])-yaw);
        if(fabsf(offset)>.74f || !bf_line_open(eye,b->probePoint)){b->probeUntil=0;return;}
        d->turn=TURN_SIGN*offset*.45f;d->sprint=0;
        if(!g_pitchCmdOn[i]){
            float pitch;
            float r=hypotf(b->probePoint[0]-p[0],b->probePoint[2]-p[2]);
            if(safe_read(so+OFF_SOLDIER_PITCH,&pitch,4) && isfinite(pitch)){
                g_pitchCmd[i]=PITCH_SIGN*(PITCH_UP*atan2f(b->probePoint[1]-eye[1],r)-pitch)*.45f;
                g_pitchCmdOn[i]=1;
            }
        }
    }
    if(!attack && (remaining<2.1f || d->fwd<.62f || fabsf(d->turn)>.55f))return;
    if(f>=b->nextStep && f>=d->jumpUntil){
        b->nextStep=f+(attack?25:escape?19:43);
        b->stepUntil=0;
        float q[3],sign=b->slide>0?-1:b->slide<0?1:bpe_roll(i,f+5)<.5f?-1:1;
        float ahead=attack?1.05f:2.35f;
        float side=attack?1.85f:fminf(escape?1.68f:1.24f,.29f*remaining);
        BPFlank axis=attack && !escape?bp_flank_axis(i,p):(BPFlank){0};
        if(axis.drive>0 && soldier_health(so)>=56){
            float lateral=axis.x*cosf(yaw)-axis.z*sinf(yaw);
            if(fabsf(lateral)>.43f && bpe_roll(i,f+19)<.48f+.42f*axis.drive)
                sign=lateral>0?1:-1;
        }
        if(!bpe_side(p,yaw,ahead,side*sign,q) ||
           (!attack && !bpz_progress(p,q,d->tx,d->tz))){
            sign=-sign;
            if(!bpe_side(p,yaw,ahead,side*sign,q) ||
               (!attack && !bpz_progress(p,q,d->tx,d->tz)))return;
        }
        float u[10];
        int action;
        if(attack){
            BPEView v=fight?o->view:(BPEView){.hp=soldier_health(so),.pressure=.6f,
                .range=bp_metres(p,intel->point),.gap=.55f,.target=.42f};
            float t[3];
            if(fight){
                if(!safe_read(o->foe+OFF_SOLDIER_POS,t,12) || !sane_pos(t))return;
                t[1]+=1.12f;
            }else memcpy(t,peek?b->probePoint:intel->point,12);
            if(cosf(yaw-atan2f(t[0]-p[0],t[2]-p[2]))<.78f)return;
            float low[]={q[0],q[1]+1.02f,q[2]},high[]={q[0],q[1]+1.58f,q[2]};
            if(!bf_line_open(high,t))return;
            int crouch=fight && bf_line_open(low,t);
            v.end=!bf_line_open(low,t);v.mid=v.start*.5f;
            v.wait=b->still?(f-b->still)/68.f:0;
            v.progress=bp_unit(.32f+.33f*bp_team[i].front+.26f*v.gap+.27f*v.wait);
            if(axis.drive>0)v.progress=.45f*v.progress+.55f*bp_step_credit(axis,q[0]-p[0],q[2]-p[2]);
            bpe_values(v,u);
            float ctx[BF_DIM]={1,bp_unit(v.hp/100),v.pressure,v.start,v.end,
                bp_unit(v.range/85),v.gap,bp_unit(v.wait),v.progress};
            for(int j=0;j<4;j++)u[6+j]+=.16f*(float)bf_rank(bpe_local+j,ctx);
            unsigned mask=(v.wait>=1 || (b->motion==BPE_SLIDE && bp_since_hit(i)<34))?2:3;
            if(crouch && (!g_fightCrouch[i] || b->attack!=BPE_LOW || v.wait<.3f))mask|=4;
            if(!d->nact && !edge && v.range>4 && v.range<35)mask|=8;
            if(f<b->shiftUntil)mask=2;
            action=bpe_motion(u+6,mask,bpe_roll(i,f+21));
            if(action==BPE_LEAP && !bp_jump_lane(i,d,p,yaw+sign*.85f,1))action=BPE_SWING;
            BPEOutcome *a=bpe_outcome+i;
            if(!a->body){
                *a=(BPEOutcome){.body=so,.at=f,.choice=action,.hp=v.hp,.axis=axis};
                memcpy(a->x,ctx,sizeof ctx);memcpy(a->from,p,12);
            }
            if(bpg_trial)bot_log("exposure: attack b=%d choice=%d edge=%d gap=%.2f",i,action,edge,v.gap);
            if(action==BPE_AIM){b->attack=0;return;}
            b->stepUntil=f+(action==BPE_LOW?16:21);
            b->attack=action;
        }else{
            int danger=b->dangerAt && f-b->dangerAt<150;
            BPTeam *s=bp_team+i;
            int report=s->reported && f-s->reported<168;
            if(escape)action=b->motion==BPE_WEAVE?BPE_WEAVE:BPE_RUN;
            else{
                float pressure=danger?.89f:bpa_pushing(i)?.81f:report?.62f:.06f;
                BPEView v={.hp=soldier_health(so),.pressure=pressure,.motion=b->speed/6,
                    .progress=.96f,.gap=.12f,.length=5};
                if(danger || report){
                    const float *src=danger?b->lastDanger:s->contact;
                    v.range=bp_metres(p,src);
                    v.start=bpe_shield(p,src,1,1);
                    bpe_route(p,q,src,v,1,1,u);
                }else{
                    v.start=bp_sheltered(i,p,yaw)*.65f;
                    v.mid=v.end=v.start;bpe_values(v,u);
                }
                action=bpe_motion(u,12,bpe_roll(i,f+49));
            }
            if(action==BPE_WEAVE && remaining>4 && (!escape || b->jump)){
                if(bp_jump_lane(i,d,p,yaw+atan2f(side,ahead)*sign,escape))b->jump=0;
            }
            if(action!=BPE_WEAVE && !escape && !danger && !report && !bpa_pushing(i))return;
            b->attack=0;b->stepUntil=f+(escape?17:21);
            b->lateral=side/ahead;
            b->routeX=d->tx;b->routeZ=d->tz;
            if(escape && bpg_trial)bot_log("zone: leg b=%d sign=%.0f before=%.2f after=%.2f",
                i,sign,remaining,hypotf(d->tx-q[0],d->tz-q[2]));
            if(bpg_trial && (escape || action==BPE_WEAVE))
                bot_log("exposure: cross b=%d evade=%d action=%d",i,escape,action);
        }
        b->sideYaw=yaw;b->slide=sign;
    }
    if(f>=b->stepUntil || (!!b->attack)!=attack || fabsf(wrap_pi(yaw-b->sideYaw))>.46f)return;
    if(attack){
        d->sprint=0;
        d->fwd=b->attack==BPE_LEAP?.85f:.46f;
        d->strafe=bp_strafe_input(b->slide*(b->attack==BPE_LOW?.63f:.94f));
        if(fight)g_fightCrouch[i]=b->attack==BPE_LOW;
    }else{
        float side=b->lateral*b->slide;
        float dx=d->tx-p[0],dz=d->tz-p[2];
        float ahead=dx*sinf(yaw)+dz*cosf(yaw),right=dx*cosf(yaw)-dz*sinf(yaw);
        if(remaining<3 || hypotf(d->tx-b->routeX,d->tz-b->routeZ)>.6f ||
           ahead+side*right<.6f*remaining)return;
        d->fwd=1;d->sprint=1;d->strafe=bp_strafe_input(side);
    }
}
