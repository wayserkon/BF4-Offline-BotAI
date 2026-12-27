/* No enemy handle in a fire plan. A dated observation is all that survives
   loss of sight. The observer owns both the memory and the cooldown. */
typedef struct {
    char *life;
    unsigned at,next,ready,expire,shot,repeat,previous;
    int source,action,team;
    float pos[3],vx,vz,point[3];
    int previousSource;
    unsigned previousRepeat;
    float previousPos[3];
} BFIntel;
static BFIntel bf_info[MAX_BOTS];
static BFIntel *bf_owner(int i,char *so,int team){
    BFIntel *b=bf_info+i;
    if(so!=b->life || b->team!=team)*b=(BFIntel){.life=so,.team=team};
    return b;
}
static void bf_note(int i,char *so,int team,const float *p,unsigned at,int type){
    BFIntel *b=bf_owner(i,so,team);
    if(!so || !sane_pos(p) || !bf_usable(H->frame,at,type))return;
    if(type!=BF_EYE && (at<=b->at || b->expire>H->frame ||
       (b->source==BF_EYE && H->frame-b->at<52)))return;
    if(type==BF_EYE){
        b->expire=0;
        unsigned gap=at-b->at;
        if(b->source==BF_EYE && gap<5)return;
        float d=hypotf(p[0]-b->pos[0],p[2]-b->pos[2]);
        if(b->source!=BF_EYE || gap>115 || d>4.f)b->repeat=0;
        else if(gap>12 && b->repeat<3)b->repeat++;
        if(b->source==BF_EYE && gap && gap<=11 && d<1.3f){
            b->vx=.5f*b->vx+30*(p[0]-b->pos[0])/gap;
            b->vz=.5f*b->vz+30*(p[2]-b->pos[2])/gap;
        }else b->vx=b->vz=0;
    }else {b->vx=b->vz=0;b->repeat=0;}
    b->source=type;b->at=at;memcpy(b->pos,p,12);
}
static void bf_sound(int i,char *so,const float *p,float bearing,float range){
    float r=roundf(range/3.f)*3.f;
    float q[]={p[0]+sinf(bearing)*r,p[1],p[2]+cosf(bearing)*r};
    bf_note(i,so,player_team(H->bots[i]),q,H->frame,BF_EAR);
}
static void bf_shared(int i,char *so,const float *p,int team){
    unsigned f=H->frame;
    if(!so || !team || team>2)return;
    int sq=player_squad(H->bots[i]);
    for(int j=0;j<H->botCount;j++){
        BPTeam *mate=bp_team+j;
        if(j!=i && mate->team==team && sq>0 && mate->squad==sq &&
           bf_usable(f,mate->reported,BF_CALL) && bp_metres(mate->contact,p)<34)
            bf_note(i,so,team,mate->contact,mate->reported,BF_CALL);
    }
    for(int j=0;j<64;j++){
        BPMarker *m=bp_events+j;
        if(m->team==team && !m->armor && m->until>f && bf_usable(f,m->recorded,BF_RADAR)
           && bp_metres(m->pos,p)<32)bf_note(i,so,team,m->pos,m->recorded,BF_RADAR);
        Downed *e=g_downed+j;
        if(e->player && !e->removed && e->team==team && bf_usable(f,e->at,BF_FALL)
           && bp_metres(p,e->pos)<18)bf_note(i,so,team,e->pos,e->at,BF_FALL);
    }
}
static int bf_clear(const float *a,const float *b){
    if(!sane_pos(a)||!sane_pos(b)||!rd64(EXE(RVA_RAYCASTER)))return 0;
    float dx=b[0]-a[0],dz=b[2]-a[2],d=hypotf(dx,dz);
    if(!(d>2))return 0;
#ifdef BF_FIELD
    return bf_line_open(a,b);
#else
    float hit[3],normal[3];
    float from[]={a[0]+dx*.55f/d,a[1],a[2]+dz*.55f/d};
    return ray_hit(from,b,hit,normal)==0;
#endif
}
/* Search for free space next to an occluded ray, never aim at a wall.
   In estimated smoke only, allow an open ray without a visible edge. */
static int bf_edge(BFIntel *b,const float *eye,float yaw,int *smoke,float *dist){
    float dt=fminf(.30f,(H->frame-b->at)/60.f+.11f);
    float x=b->pos[0]+b->vx*dt,z=b->pos[2]+b->vz*dt;
    float dx=x-eye[0],dz=z-eye[2],r=hypotf(dx,dz);
    if(!(r>=4 && r<36) || fabsf(eye[1]-1.6f-b->pos[1])>2.65f ||
       cosf(yaw-atan2f(dx,dz))<.48f)return 0;
    *dist=r;
    float sign=b->vx*dz-b->vz*dx>=0?1:-1;
    if(bf_mix(b->at)%4==0)sign=-sign;
    int open=0,edge=0;
    float pts[9][3];int clear[9]={0};
    for(int k=0;k<9;k++){
        float off=k?sign*((k&1)?1:-1)*((k+1)/2)*fminf(1.15f,.52f+.028f*r):0;
        float *q=pts[k];q[0]=x+off*dz/r;q[2]=z-off*dx/r;
        q[1]=b->pos[1]+.76f+(bf_mix(b->at+k)%44)*.01f;
        clear[k]=bf_clear(eye,q);
        if(clear[k] && !open){memcpy(b->point,q,12);open=1;}
        if(k){
            int prev=k<=2?0:k-2;
            if(clear[prev]!=clear[k]){
                memcpy(b->point,clear[k]?q:pts[prev],12);
                edge=1;break;
            }
        }
    }
    *smoke=open && bf_smoked(eye,b->point);
    return open && (edge || *smoke);
}
/* A newly acquired gadget can already be aligned. Validate both its
   intended point and the current shot with one snapshot of the roster. */
static int bf_friend(int i,const float *eye,const float *q,const float *other,int team){
    char *players[128];int n=all_players(players,128);
    if(n<=0||n>128)return 1;
    int off=bp_ff_off();
    for(int k=0;k<n;k++){
        char *pl=players[k];if(pl==H->bots[i] || player_team(pl)!=team)continue;
        char *so=player_soldier(pl);float p[3];if(!so)continue;
        if(!safe_read(so+OFF_SOLDIER_POS,p,12)||!sane_pos(p))return 1;
        p[1]+=1;
        if(bf_shot_lane(eye,q,p,off) || (other && bf_shot_lane(eye,other,p,off)))return 1;
    }
    return 0;
}
/* One-frame overlay, called after steering. Never own d->nact, enemy,
   aimAt or the objective. A visible fight or a gadget always wins. */
static int bf_pressure(int i,BotDrive *d){
    unsigned f=H->frame;BFIntel *b=bf_info+i;
    if(!g_brain || d->manual || d->enemy || d->nact || d->pistol || g_inject[i].n ||
       g_inCover[i] || g_giveOn[i] || g_placeAt[i] || g_reviving[i] || g_rocketVeh[i] ||
       g_nadeAt[i] || g_gliding[i] || g_hideVeh[i] || g_repVeh[i] || g_passive[i] ||
       f<d->reloadUntil || f<d->sideUntil || f<d->vaultUntil ||
       f-g_fightSoldierAt[i]<120 || bp_since_hit(i)<42){b->expire=0;return 0;}
    if(f>=b->expire && ((f+7*i)%16 || f<b->next))return 0;
    char *pl=H->bots[i],*so=player_soldier(pl);int team=player_team(pl);
    if(!so || player_vehicle(pl) || team<1 || team>2)return 0;
    b=bf_owner(i,so,team);
    float p[3],yaw,pitch;
    if(!safe_read(so+OFF_SOLDIER_POS,p,12)||!sane_pos(p) ||
       !safe_read(so+OFF_SOLDIER_YAW,&yaw,4)||!safe_read(so+OFF_SOLDIER_PITCH,&pitch,4) ||
       !isfinite(yaw+pitch))return 0;
    float eye[]={p[0],p[1]+1.6f,p[2]};
#ifdef BF_FIELD
    eye[1]=p[1]+bf_eye_height(so);
#endif
    if(f>=b->expire){
        bf_shared(i,so,p,team);
        if(!bf_usable(f,b->at,b->source) || f-b->at<7 || b->previous==b->at)return 0;
        /* A refreshed ping at the same corner is not another chance to
           roll. A different floor, a fresh re-peek or expiry releases it. */
        if(b->source==b->previousSource && b->repeat==b->previousRepeat &&
           bf_usable(f,b->previous,b->source) && fabsf(b->pos[1]-b->previousPos[1])<1.5f &&
           hypotf(b->pos[0]-b->previousPos[0],b->pos[2]-b->previousPos[2])<2.5f)return 0;
        int mag,res,smoke=0;float r;
        if(!bf_primary(pl,&mag,&res)||mag<7||res<5||!bf_edge(b,eye,yaw,&smoke,&r))return 0;
#ifdef BP_ADVISOR
        int goal=bp_raid_goal(i);
        if(goal>=0 && r>15 && bp_since_hit(i)>110 &&
           bp_metres(b->point,bp_flags[goal].pos)>bp_metres(p,bp_flags[goal].pos)-5){
            b->previous=b->at;b->previousSource=0;return 0;
        }
#endif
        int style=bf_style(i,team),support=(BOT_CLASS(i)&3)==2;
        unsigned seed=bf_mix((i+1)*5077u+team*191u+b->at*2654435761u+b->source*237u);
        float age=(float)(f-b->at)/bf_age(b->source);
        float trust=b->source==BF_EYE?.96f:b->source==BF_CALL?.79f:b->source==BF_RADAR?.72f:b->source==BF_EAR?.61f:.38f;
        int moving=0;
        for(int j=0;j<H->botCount;j++){
            BPTeam *m=bp_team+j;
            if(j!=i && m->team==team && m->mobile && m->front && DRIVE(j)->fwd>.5f &&
               bp_metres(m->position,p)<18 && fabsf(m->position[1]-p[1])<3.5f)moving++;
        }
        float x[]={trust,age,r/36.f,smoke!=0,bf_unit(b->repeat*.45f),
                   bf_unit(mag/30.f),d->sprint?1.f:bp_team[i].front?.65f:.15f,
                   moving?(support || style==BF_PIN || moving>=2?1.f:.7f):.1f};
        BFTiming timing=bf_timing(x,bp_active,style,support,bf_age(b->source)-(f-b->at),seed);
        int a=timing.action;
        b->previous=b->at;b->previousSource=b->source;b->previousRepeat=b->repeat;
        memcpy(b->previousPos,b->pos,12);b->next=f+32;
#ifdef BP_ADVISOR
        if(bpg_trial)bot_log("timing: draw b=%d cue=%u source=%d frame=%u enabled=%d mask=%u model=%.3f,%.3f,%.3f,%.3f confidence=%.3f rule=%d chance=%.3f prior=%.3f p=%.3f,%.3f,%.3f,%.3f roll=%.4f pick=%d",
            i,b->at,b->source,f,bp_active,timing.allowed,timing.model[0],timing.model[1],timing.model[2],timing.model[3],
            timing.confidence,timing.rule,timing.chance,timing.prior,timing.p[0],timing.p[1],timing.p[2],
            timing.p[3],timing.roll,a);
#endif
        if(!a){
#ifdef BP_EXPOSURE_H
            /* The timing policy can decline a shot but still offer a
               short peek into the checked, unobstructed lane. */
            BPReact *m=bp_react+i;
            if(m->body==so && age<.63f && !g_prone[i] && !g_hold[i] && d->mode==3 &&
               d->fwd>.5f && fabsf(bp_angle(atan2f(b->point[0]-p[0],b->point[2]-p[2])-yaw))<.65f){
                m->probeUntil=f+18;m->nextStep=f;
                memcpy(m->probePoint,b->point,12);
            }
#endif
            return 0;
        }
        b->action=a;b->shot=0;
        b->ready=f+bf_delay(a,seed);
        b->expire=b->ready+26;b->next=f+142+(seed%137);
    }
    if(!bf_usable(f,b->at,b->source) || !bf_clear(eye,b->point)){b->expire=0;return 0;}
    float dx=b->point[0]-eye[0],dz=b->point[2]-eye[2],r=hypotf(dx,dz);
    float err=bp_angle(atan2f(dx,dz)-yaw),pe=PITCH_UP*atan2f(b->point[1]-eye[1],r)-pitch;
    if(fabsf(err)>1.3f || r<3){b->expire=0;return 0;}
    d->turn=fmaxf(-1,fminf(1,TURN_SIGN*err*.68f));d->sprint=0;
    g_pitchCmd[i]=fmaxf(-1,fminf(1,PITCH_SIGN*pe*.56f));g_pitchCmdOn[i]=1;
    if(f<b->ready || fabsf(err)>.048f || fabsf(pe)>.055f)return 0;
    float end[]={eye[0]+r*sinf(yaw),eye[1]+r*tanf(pitch*PITCH_UP),eye[2]+r*cosf(yaw)};
    int mag,res;
    if(!bf_clear(eye,end)||bf_friend(i,eye,end,NULL,team)||!bf_primary(pl,&mag,&res)||mag<4||res<=0){
        b->expire=0;return 0;
    }
#ifdef BF_FIELD
    if(!bf_barrel(eye,yaw,pitch,r)){b->expire=0;return 0;}
#endif
    if(!b->shot){
        bf_record_use(i,0,NULL);
        b->shot=f;b->expire=f+(b->action==3?16:8)+bf_mix(f+i)%5;
        bot_log("field: prefire b=%d source=%d plan=%d age=%u smoke=%d mag=%d cue=%u",i,b->source,b->action,f-b->at,bf_smoked(eye,b->point),mag,b->at);
    }
    return 1;
}
