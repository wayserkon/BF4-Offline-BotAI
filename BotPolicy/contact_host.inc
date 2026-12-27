/* This runs only after a checked infantry sighting. Exposure uses three
   pose-relative samples, not engine hitboxes or a claim of exact accuracy. */
#include "contact.h"
typedef struct {
    char *body,*foe;
    unsigned at,first,reportAt,logged;
    int action,share;
    float exposed;
    BPEView view;
    float goal[3];
} BPOpen;
static BPOpen bp_open[MAX_BOTS];
static float bp_exposure(const float *eye,const float *feet,float height){
    float seen=0;
    for(int k=0;k<3;k++){
        float p[]={feet[0],feet[1]+height*(k==0?.32f:k==1?.75f:1.f),feet[2]};
        if(bf_line_open(eye,p))seen+=1.f/3;
    }
    return seen;
}
static int bp_step_safe(const float *me,float x,float z,float *out){
    float q[]={me[0]+x,me[1],me[2]+z};
    if(!bp_side_node(me,q,out) || bp_metres(out,q)>1.2f || fabsf(out[1]-me[1])>.65f ||
       bp_metres(me,out)<.9f)return 0;
    for(int k=1;k<=2;k++){
        float a[]={me[0],me[1]+k*.72f,me[2]},b[]={out[0],out[1]+k*.72f,out[2]};
        if(!bf_line_open(a,b))return 0;
    }
    return 1;
}
/* Returns true only while a legal temporary movement owns the trigger.
   A new hit, an expired move, or bad geometry hands it back immediately. */
static int bp_opening(int i,BotDrive *d,char *so,char *foe,const float *me,
                      const float *ep,const float *eye,float yaw,const BPView *v){
    BPOpen *o=bp_open+i;
    unsigned f=H->frame;
    int fresh=o->body!=so || o->foe!=foe || f-o->at>60;
    if(fresh)*o=(BPOpen){.body=so,.foe=foe,.first=f,.logged=o->logged,.reportAt=o->reportAt};
    float dx=ep[0]-me[0],dz=ep[2]-me[2],r=hypotf(dx,dz);
    if(!isfinite(r) || r<.5f)return 0;
    float x=dx/r,z=dz/r;
    int hit=bp_since_hit(i)<35 || v->recent_attacker;
    if(fresh || f-o->at>=22 || (hit && o->action==BP_CLOSE_IN)){
        o->at=f;
        float enemyEye[]={ep[0],ep[1]+bf_eye_height(foe),ep[2]};
        float ours=bp_exposure(enemyEye,me,bf_eye_height(so));
        float theirs=bp_exposure(eye,ep,bf_eye_height(foe));
        o->exposed=theirs;
        float hp=soldier_health(so),facing=.5f,motion=0,usingKit=0;
        int friendly=0,threats=1,fire=hit,checks=0,team=player_team(H->bots[i]);
        float pressure=0;
        int pauses=0,opening=0;
        for(int j=0;j<bp_walk_count;j++){
            BPWalker *w=bp_walk+j;
            if(w->body==so)continue;
            float ax=w->pos[0]-me[0],az=w->pos[2]-me[2],dist=hypotf(ax,az);
            if(w->team==team){if(dist<23 && fabsf(w->pos[1]-me[1])<3)friendly++;continue;}
            if(w->team!=3-team || !(dist>.2f))continue;
            if(w->body!=foe){
                if(dist>42 || checks>=4 || threats>=4 ||
                   ax*sinf(yaw)+az*cosf(yaw)<dist*.5f)continue;
                float p[]={w->pos[0],w->pos[1]+1.1f,w->pos[2]};
                checks++;
                if(!bf_line_open(eye,p) || bf_smoked(eye,p))continue;
                threats++;
            }
            float toward=(-ax*sinf(w->yaw)-az*cosf(w->yaw))/dist;
            int jbot=bot_index(w->who);
            int busy=jbot>=0 && (g_giveOn[jbot] || g_placeAt[jbot] ||
                g_reviving[jbot] || g_rocketVeh[jbot] || g_nadeAt[jbot]);
            int shooting=jbot>=0 && toward>.935f && DRIVE(jbot)->nact && DRIVE(jbot)->act[0]==ACT_FIRE;
            int gap=bp_observe_gap(i,so,w->who,w->body);
            pauses+=gap;
            if(w->body==foe){
                facing=bp_unit((toward+.05f)*1.15f);
                motion=bp_unit(w->speed/5.5f);
                usingKit=busy || gap;
                opening=gap;
            }else{
                pressure+=shooting?1.6f:gap?.22f:busy?.32f:toward<.25f?.5f:w->speed>4?.75f:1.f;
            }
            if(shooting)fire=1;
        }
        BPHandling *hand=bp_hand+i;
        o->view=(BPEView){.hp=hp,.pressure=fire?1:bp_unit(.15f+.45f*facing+.16f*pressure),
            .start=1-ours,.range=r,.target=theirs,.gap=opening?1:1-facing,.motion=hand->move};
        float precision=bp_unit(1-.008f*hand->aim_chance-.003f*hand->kick_chance-
            .20f*hand->cross-.22f*fabsf(hand->flick)-.14f*hand->move);
        float reach=v->gun?v->gun->active:bp_range[v->kit].automatic;
        float rangeRatio=bp_unit(r/fmaxf(reach,8.f));
        float side[3],advance[3],back[3];
        unsigned allowed=1;
        int mobile=!d->manual && !g_reviving[i] && !g_inCover[i] && !g_prone[i] &&
             !g_gliding[i] && !g_boardUntil[i] && !g_giveOn[i] && !g_placeAt[i] &&
             f>=d->reloadUntil && f>=d->jumpUntil && f>=d->vaultUntil &&
             r>6 && f-o->first<96 && hp>0 && f>=bp_react[i].anchor;
        if(mobile && !fire && !bp_bots[i].started && r>12 && (facing<.8f || opening) &&
           bp_step_safe(me,3.6f*x,3.6f*z,advance))allowed|=1u<<BP_CLOSE_IN;
        if(mobile && ours>.34f){
            for(int k=0;k<2;k++){
                float sign=((i+k)&1)?1:-1;
                if(!bp_step_safe(me,2.4f*sign*z,-2.4f*sign*x,side))continue;
                float after=bp_exposure(enemyEye,side,bf_eye_height(so));
                if(after<ours-.15f){allowed|=1u<<BP_STEP_COVER;break;}
            }
        }
        if(mobile && (fire || hp<55) && bp_step_safe(me,-3*x,-3*z,back) &&
           bp_exposure(enemyEye,back,bf_eye_height(so))<ours)allowed|=1u<<BP_EVADE;
        float in[]={bp_unit(hp*.01f),bp_unit(friendly*.25f),bp_unit(((opening?.30f:1.f)+pressure)*.25f),
                    ours,theirs,facing,usingKit,motion,precision,rangeRatio,!!fire,
                    !!(allowed&(1u<<BP_STEP_COVER)),bp_aggressive(i)};
        BFTempo *m=bf_tempo+i;
        float bold=bf_momentum(m,so,f,i,team,hp,fire);
        if(hp<38 || r<8 || fire)o->action=bp_open_policy(in,allowed,&o->share);
        else {
            float score[5]={0};
            bp_open_values(in,&o->share,score);
            /* Only bias a legal close-in step, never track an unseen foe. */
            if(allowed&(1u<<BP_CLOSE_IN)){
                float weak=bpu_weak(BPU_SIGHT,bpu_project(soldier_health(foe),
                    fmaxf(0,r-6)/5.6f,bpu[i].aidAt && f-bpu[i].aidAt<60?bpu[i].aid:0,0),0);
                score[BP_CLOSE_IN]+=.14f*bpu_continue[1]*weak/(1+pressure);
                score[BP_CLOSE_IN]+=.105f*bp_siege_push(i)/(1+pressure);
            }
            score[BP_SHOOT]+=.008f;score[BP_CLOSE_IN]+=.024f*bold;
            score[BP_STEP_COVER]-=.017f*bold;
            o->action=bf_choose(score,4,allowed,fresh?-1:o->action,.026f,bf_next_choice(m,i,f));
        }
        if(o->action)memcpy(o->goal,o->action==BP_CLOSE_IN?advance:o->action==BP_STEP_COVER?side:back,12);
        if(!o->logged || f-o->logged>210 || (o->action && f-o->logged>60)){
            bot_log("policy: contact b=%d enemies=%d fire=%d own=%.2f target=%.2f precision=%.2f facing=%.2f gear=%d range=%.2f allowed=%u choice=%d share=%d gaps=%d",
                    i,threats,fire,ours,theirs,precision,facing,(int)usingKit,rangeRatio,allowed,o->action,o->share,pauses);
            o->logged=f;
        }
    }
    if(o->share){
        bp_report(i,ep);
        if(!o->reportAt || f-o->reportAt>=165){bot_spot(H->bots[i],d->enemy,0);o->reportAt=f;}
    }
    if(!o->action || f-o->first>=96 || d->manual || g_inCover[i] || f<d->reloadUntil ||
       f<d->jumpUntil || f<d->vaultUntil || (hit && o->action==BP_CLOSE_IN))return 0;
    float a=o->goal[0]-me[0],b=o->goal[2]-me[2],len=hypotf(a,b);
    if(!(len>.65f && len<5) || fabsf(o->goal[1]-me[1])>1.f){o->action=0;return 0;}
    d->sprint=0;
    d->fwd=.91f*(a*sinf(yaw)+b*cosf(yaw))/len;
    d->strafe=bp_strafe_input(.91f*(a*cosf(yaw)-b*sinf(yaw))/len);
    return 1;
}
