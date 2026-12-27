/* Short steering experiment. Learn how to pass a corner before the
   long-range stuck detector gives up on the entire route. */
typedef struct {
    char *body;
    unsigned last,at;
    int fine,trial,shift,valid;
    float p[3],tx,tz,ty,dx,dz,target[3],obs[BF_DIM];
} BPWall;
static BPWall bp_wall[MAX_BOTS];
static BFRouter bp_clearance;
/* Move along the incoming segment while turning toward the outgoing
   segment. Leave the ordinary vault and progress checks in control. */
static void bp_bend(int i,BotDrive *d,const float *p,float x,float z,float yaw){
    if(!bp_active || d->mode!=3 || d->enemy || d->manual || d->nact || g_aimPtOn[i] ||
       g_inCover[i] || g_hold[i] || bf_exiting(i) || g_reviving[i] || g_giveOn[i] ||
       H->frame<d->vaultUntil || H->frame<d->jumpUntil || H->frame<d->backUntil ||
       g_pathK[i]<0 || g_pathK[i]+1>=g_pathN[i])return;
    float *w=g_path[i]+3*g_pathK[i],dx=x-p[0],dz=z-p[2],r=hypotf(dx,dz);
    if(r<.1f)return;
    /* The view lags behind a change of direction. Keep the velocity on
       the intended line instead of walking an arc into the inside wall. */
    float along=(dx*sinf(yaw)+dz*cosf(yaw))/r;
    float across=(dx*cosf(yaw)-dz*sinf(yaw))/r;
    if(along<.96f){
        d->sprint=0;
        d->fwd=along;d->strafe=bp_strafe_input(across);
    }
    if(r>3.4f || x!=w[0] || z!=w[2] || fabsf(w[1]-p[1])>1.5f)return;
    float vx=w[3]-x,vz=w[5]-z,h=hypotf(vx,vz);
    if(h<.1f)return;
    dx/=r;dz/=r;vx/=h;vz/=h;
    float dot=dx*vx+dz*vz;
    if(dot>.88f)return;
    float ease=fminf(1,(3.4f-r)*.43f);
    float turn=atan2f(vx*dz-vz*dx,dot)*ease;
    float angle=remainderf(atan2f(across,along)+turn,6.2831853f);
    d->turn=fmaxf(-1,fminf(1,TURN_SIGN*angle*.55f));
    d->sprint=along>.96f && r>2.5f && H->frame>=d->reloadUntil;
    d->fwd=along;d->strafe=bp_strafe_input(across);
}
static void bp_wall_init(void){
    bp_clearance=bp_nav_seed[2];
    memset(bp_wall,0,sizeof bp_wall);
}
static void bp_corner(int i,char *body,BotDrive *d,const float *p,float *x,float *z,int fine){
    BPWall *s=bp_wall+i;
    unsigned f=H->frame;
    if(fine || !bp_active || !g_nav || g_navBuilding || d->mode!=3 || d->manual || d->enemy ||
       g_gliding[i] || d->nact || g_aimPtOn[i] || g_giveOn[i] || g_reviving[i] ||
       g_hold[i] || g_inCover[i] || g_boardUntil[i] || g_placeAt[i] || g_repVeh[i] ||
       f<d->jumpUntil || f<d->vaultUntil || f<d->sideUntil || f<d->backUntil ||
       bf_exiting(i) || hypotf(p[0]-d->tx,p[2]-d->tz)<4){
        s->valid=0;return;
    }
    if(s->valid && (s->body!=body || f-s->last>2 || s->fine!=fine ||
       hypotf(s->tx-d->tx,s->tz-d->tz)>2.5f || isfinite(s->ty)!=isfinite(g_driveTy[i]) ||
       fabsf(s->ty-g_driveTy[i])>1.2f))s->valid=0;
    s->last=f;
    int sample=(f+i*13u)%(d->sprint?15:30)==0;
    if(!sample && (!s->valid || !s->shift || f-s->at>=19))return;
    float dx=*x-p[0],dz=*z-p[2],r=hypotf(dx,dz);
    if(!sample){
        if((dx*s->dx+dz*s->dz)<.45f*r || bp_metres(p,s->target)<.43f){s->shift=0;return;}
        *x=s->target[0];*z=s->target[2];return;
    }
    float speed=.5f;
    if(s->valid && (f-s->at==30 || f-s->at==15)){
        float ux=p[0]-s->p[0],uz=p[2]-s->p[2];
        float scale=30.f/(f-s->at);
        float forward=(ux*s->dx+uz*s->dz)*scale;
        speed=bf_unit(hypotf(ux,uz)*scale/2);
        if(s->trial && ux*ux+uz*uz<20 && fabsf(s->p[1]-p[1])<1.25f){
            float reward=.8f*bf_unit(forward/1.6f)+.2f*speed;
            if(bf_learn(&bp_clearance,s->obs,reward) && bpf_trial){
                float *a=s->obs;
                bot_log("corner: sample %.4f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
                  reward,a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7],a[8]);
            }
        }
    }
    s->valid=0;
    if(!(r>1.5f) || player_vehicle(H->bots[i]))return;
    dx/=r;dz/=r;
    *s=(BPWall){.body=body,.at=f,.last=f,.fine=fine,.valid=1,.dx=dx,.dz=dz,
                .tx=d->tx,.tz=d->tz,.ty=g_driveTy[i]};
    memcpy(s->p,p,12);
    /* Look ahead for roughly half a second, never past the current bend. */
    float look=fminf(r-.10f,d->sprint?3.7f:2.55f);
    int blocked[3],count=0;
    for(int j=-1;j<=1;j++){
        float a[]={p[0]+j*.34f*dz,p[1]+.88f,p[2]-j*.34f*dx};
        float b[]={a[0]+look*dx,a[1],a[2]+look*dz};
        count+=(blocked[j+1]=!bf_line_open(a,b));
    }
    if(!count && speed>.36f)return;
    float best=-1.e6f;
    for(int j=0;j<3;j++){
        int side=j==0?0:j==1?-1:1;
        float step=fminf(look,blocked[1]?1.18f:1.65f),offset=(blocked[1]?1.10f:.78f)*side;
        float q[]={p[0]+step*dx+offset*dz,p[1],p[2]+step*dz-offset*dx};
        if(side){
            float a[]={q[0],q[1]+.54f,q[2]},b[]={q[0],q[1]-.52f,q[2]},hit[3],normal[3];
            if(!ray_hit(a,b,hit,normal) || normal[1]<.76f || !bf_floor_link(p,hit))continue;
            q[1]=hit[1];
        }
        float obs[BF_DIM]={1,speed,blocked[1],count/3.f,side!=0,side*1.f,
            side*(blocked[2]-blocked[0]),(side!=0)*speed,(side!=0)*blocked[1]};
        float explore=(bf_mix(f*23u+71u*i+j*2341u)>>8)/16777216.f;
        float score=.55f*(float)bf_rank(&bp_clearance,obs)+.45f*BPF_RETURN(corner,obs)+.10f*explore;
        if(count && !side)score-=blocked[1]?.75f:.20f;
        if(side && blocked[1+side] && !blocked[1-side])score-=.55f;
        if(score>best){
            best=score;s->shift=side;s->trial=1;
            memcpy(s->obs,obs,sizeof obs);memcpy(s->target,q,12);
        }
    }
    if(s->shift){
        *x=s->target[0];*z=s->target[2];
        if(bpf_trial && count && look>2 && speed>.36f)
            bot_log("corner: anticipate b=%d look=%.2f",i,look);
    }
}
