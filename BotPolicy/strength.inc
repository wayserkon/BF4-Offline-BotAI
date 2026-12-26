#include "strength.h"
static BPForce bp_units[3][33];
static void bp_read_units(int side){
    memset(bp_units[side],0,sizeof bp_units[side]);
    char *players[128];int n=all_players(players,128);
    if(n<0 || n>128)return;
    static char *seen[3];static int high[3];
    for(int j=0;j<n;j++){
        char *p=players[j],*body;
        if(player_team(p)!=side || !(body=player_soldier(p)))continue;
        int i=bot_index(p),sq=player_squad(p),riding=player_vehicle(p)!=NULL;
        float hp=soldier_health(body),ammo=-1;
        if(!(hp>0 && hp<=150))continue;
        int role=-1,mag,reserve,busy=0;
        if(i>=0){
            role=BOT_CLASS(i)&3;
            busy=DRIVE(i)->enemy!=NULL || bp_since_hit(i)<105;
        }else{
            if(body!=seen[side]){seen[side]=body;high[side]=0;}
            for(int k=0;k<4;k++)if(gear_entry(p,kClassGear[k][0]) ||
                (k<=1 && gear_entry(p,kClassGear[k][1]))){
                role=k;break;
            }
        }
        if(!riding && bf_primary(p,&mag,&reserve)){
            int now=mag+reserve;
            if(i<0 && now>high[side])high[side]=now;
            int peak=i>=0 && bf_patient[i]==body?bf_capacity[i]:i<0?high[side]:0;
            if(!now)ammo=0;
            else if(peak>0)ammo=bf_unit((float)now/peak);
        }
        int at=riding || role!=1?-1:bf_launcher(p);
        int drops=riding || (role!=0 && role!=2)?-1:bf_gadget_count(p,gear_entry(p,kClassGear[role][0]));
        int grenade=riding?-1:bf_rounds(body,6);
        for(int a=0;a<2;a++){
            if(a && (sq<1 || sq>32))break;
            BPForce *u=&bp_units[side][a?sq:0];
            bp_count_unit(u,role,hp,ammo,busy,riding);
            u->empty+=at==0;u->launchers+=at>=0;
            if(at>0)u->rockets+=at>6?6:at;
            u->boxes+=role==2 && drops>0;u->medkits+=role==0 && drops>0;
            u->grenades+=grenade>0;
        }
    }
}
#include "logistics.inc"
static void bp_force_input(int t,int sq,BPFront z,int k,float d,int gap,float *x){
    BPForce *s=&bp_units[t][sq],*all=bp_units[t];
    bp_force_features(s,x);
    float g[11];bp_force_features(all,g);
    for(int j=0;j<8;j++)x[11+j]=g[j];
    x[19]=bf_unit(s->count/(sq?5.f:32.f));x[20]=bf_unit(d/230);
    x[21]=bf_unit(z.infantry/9);x[22]=bf_unit(z.opponents/5);
    x[23]=bf_unit(z.armor/2);x[24]=bf_unit(z.vehicles/2);
    x[25]=bf_unit(.5f+.1f*gap);x[26]=bp_flags[k].state[t]==BP_TAKING;
    x[27]=bp_flags[k].state[t]==BP_CONTEST;
    float n=fmaxf(1,s->count);
    x[28]=s->rockets/(6*n);x[29]=s->empty/n;x[30]=s->boxes/n;
    x[31]=s->medkits/n;x[32]=s->grenades/n;x[33]=s->launchers/n;
    x[34]=all->rockets/(6*fmaxf(1,all->count));x[35]=all->boxes/fmaxf(1,all->count);
    x[36]=x[20]*x[4];x[37]=x[22]*x[6];x[38]=x[23]*x[28];x[39]=!!sq;
}
static float bp_force_score(int t,int sq,BPFront z,int k,float d,int gap){
    float x[BP_FORCE_DIM];bp_force_input(t,sq,z,k,d,gap,x);
    float ratio=x[4]*.5f+.3f*x[6]+.2f*x[2];
    float danger=x[22]+.8f*x[23];
    /* Different skills matter in different places. Shrink the contribution
       of any single factor and keep route legality upstream. */
    float fit=(x[1]-.25f)*12*x[23]+(x[0]-.25f)*8*danger+
              (x[3]-.25f)*4*x[20]+(x[2]-.25f)*6*x[18];
    fit+=x[23]*(9*x[28]-22*x[29])+danger*(5*x[31]+3*x[32]);
    float learned=bp_force_estimate(x)-.5f;
    return fit-(1-ratio)*(6*danger+5*x[20])+
           BP_FORCE_LIVE*(8+3*danger+4*x[20])*learned;
}
/* Outcome labels follow the original lives for 12 seconds. Capture only
   aggregate features, never player names or positions, in local trials. */
typedef struct {
    unsigned f;float x[BP_FORCE_DIM],point[3],distance[MAX_BOTS];
    char *body[MAX_BOTS];int n;
} BPWindow;
static BPWindow bp_windows[3][33][4];
static void bp_force_sample(int t,int sq,BPFront *z,int k,float d,int gap){
    static int trial=-1;
    if(trial<0)trial=GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0;
    if(!trial)return;
    unsigned f=H->frame;
    BPWindow *m=&bp_windows[t][sq][(f/180)%4];
    if(m->n && f-m->f>=720 && f-m->f<=750){
        float outcome=0;
        for(int i=0;i<H->botCount;i++){
            BPTeam *s=bp_team+i;float vp[3];const float *p=s->position;
            if(!m->body[i] || m->body[i]!=s->body || s->team!=t || (sq && s->squad!=sq))continue;
            if(!s->mobile){
                char *v=player_vehicle(H->bots[i]);if(!v || !vehicle_pos(v,vp))continue;
                p=vp;
            }
            if(!sane_pos(p))continue;
            float now=hypotf(p[0]-m->point[0],p[2]-m->point[2]);
            float step=bf_unit((m->distance[i]-now)/26.f);
            outcome+=fmaxf(step,bf_unit((38-now)/20));
        }
        char line[BP_FORCE_DIM*10+1];int len=0;
        for(int a=0;a<BP_FORCE_DIM;a++)len+=snprintf(line+len,sizeof line-len," %.3f",m->x[a]);
        bot_log("force: %d %.4f%s",!!sq,outcome/m->n,line);
    }
    memset(m,0,sizeof *m);
    if(k<0 || !bp_flags[k].valid)return;
    m->f=f;memcpy(m->point,bp_flags[k].pos,12);
    bp_force_input(t,sq,z[k],k,d,gap,m->x);
    for(int i=0;i<H->botCount;i++){
        BPTeam *s=bp_team+i;float vp[3];const float *p=s->position;
        if(s->team!=t || !s->body || (sq && s->squad!=sq))continue;
        if(!s->mobile){
            char *v=player_vehicle(H->bots[i]);if(!v || !vehicle_pos(v,vp))continue;
            p=vp;
        }
        if(!sane_pos(p))continue;
        m->body[i]=s->body;m->n++;
        m->distance[i]=hypotf(p[0]-m->point[0],p[2]-m->point[2]);
    }
}
