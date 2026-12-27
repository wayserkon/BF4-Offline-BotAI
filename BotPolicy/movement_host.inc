/* Only the visible, validated infantry target can request a movement plan.
   A stale plan has no authority over the trigger, gaze, or target selection. */
typedef struct {
    char *body,*foe;
    unsigned until,logAt;
    int plan,sign;
} BPMotion;
static BPMotion bp_motion[64];
static int bp_footwork(int i,BotDrive *d,char *so,char *foe,const float *me,
                       float dx,float dz,const BPView *v){
    if((unsigned)i>=64)return 0;
    BPMotion *m=bp_motion+i;
    BPTeam *s=bp_team+i;
    unsigned f=H->frame;
    if(bp_react[i].body==so && f<bp_react[i].anchor && !d->manual && !g_inCover[i] &&
       !g_reviving[i] && !g_gliding[i] && v->distance>5){
        d->sprint=0;d->fwd=0;d->strafe=0;
        return 1;
    }
    if(!bp_active || !s->mobile || s->body!=so || d->manual || f<d->reloadUntil ||
       g_reviving[i] || g_inCover[i] || g_prone[i] || g_boardUntil[i] ||
       g_aimPtOn[i]==2 || g_gliding[i] || v->distance<3 || v->distance>60 ||
       v->kit==BP_RECON || v->facing<.70f || !g_nav || g_navBuilding){
        m->plan=0;return 0;
    }
    if(m->body!=so || m->foe!=foe)*m=(BPMotion){.body=so,.foe=foe};
    if(f%15==0){
        float range=hypotf(dx,dz);
        if(range<1)return 0;
        float rx=dz/range,rz=-dx/range;
        int left=0,right=0,support=0,crowd=0;
        for(int j=0;j<H->botCount;j++){
            BPTeam *mate=bp_team+j;
            if(i==j || !mate->mobile || mate->team!=s->team)continue;
            float x=mate->position[0]-me[0],z=mate->position[2]-me[2];
            if(fabsf(mate->position[1]-me[1])>3 || x*x+z*z>18*18)continue;
            support++;
            float side=rx*x+rz*z;
            if(fabsf(side)<3 && x*dx+z*dz>0)crowd++;
            if(x*x+z*z<81){if(side<0)left++;else right++;}
        }
        int sign=left==right?(((f/60+i)&1)?1:-1):left<right?-1:1;
        float goal[3]={me[0]+sign*rx*2,me[1],me[2]+sign*rz*2},safe[3],flag[3];
        int room=bp_side_node(me,goal,safe) && bp_metres(safe,goal)<1.25f;
        int at=g_secFlag[i]>=0 && g_secFlag[i]<g_flagN && flag_pos(g_secFlag[i],flag) &&
               bp_metres(me,flag)<28;
        float hp=soldier_health(so);
        if(!(hp>0 && hp<=150))return 0;
        float style=bp_unit(.25f+.42f*s->front+.16f*bp_bonus(i+1)+.21f*bp_siege_push(i)+((i*53)%21)*.01f);
        int plan=bp_choice(i,(BPQuery){so,foe,s->team,2,
            {bp_unit(range/60),bp_unit(hp/100),bp_unit(crowd/3.f),at!=0,
             bp_unit(support/4.f),1-bp_unit(bp_since_hit(i)/240.f),room!=0,-1-style}},-1);
        m->plan=0;
        if(plan<0)return 0;
        if(!room && (plan==1 || plan==3))return 0;
        if(plan==2 && (hp<38 || range<6 || (s->medic && (s->partner || s->human))))plan=0;
        m->plan=plan+1;m->sign=room?(int)bp_strafe_input(sign):0;m->until=f+15;
        bp_box->moves++;
        if(!m->logAt || f-m->logAt>=180){
            bot_log("policy: duel bot=%d rank=%d move=%d support=%d lane=%d",i,
                    bp_tier(i+1),plan,support,crowd);
            m->logAt=f;
        }
    }
    if(!m->plan || f>=m->until)return 0;
    d->sprint=0;
    switch(m->plan){
        case 1:d->fwd=0;d->strafe=m->sign*.18f;break;
        case 2:d->fwd=.13f;d->strafe=m->sign*.68f;break;
        case 3:d->fwd=v->distance>8?.91f:.22f;d->strafe=m->sign*.24f;break;
        case 4:d->fwd=.45f;d->strafe=m->sign*.81f;break;
    }
    return m->plan;
}
