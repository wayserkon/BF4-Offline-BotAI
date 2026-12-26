/* An escort shares an objective with a ground vehicle. Its waypoint is
   on an approach lane, never the driver's moving position. */
typedef struct {char *body,*vehicle;float goal[3];unsigned until,next;int flag,side;} BPWing;
static BPWing bp_wings[MAX_BOTS];
static struct {unsigned until;int flag,side;} bp_armor_goal[MAX_BOTS];
static int bp_relief_target(int driver,int fallback,const float *vp){
    int side=player_team(H->bots[driver]);
    if(side<1 || side>2)return fallback;
    int previous=bp_armor_goal[driver].flag;
    if(bp_armor_goal[driver].side==side && H->frame<bp_armor_goal[driver].until &&
       bp_armor_goal[driver].until-H->frame<=90){
        if(previous<0)return fallback;
        if(bp_guarded(previous,side) && (bp_flags[previous].alert[side].directed ||
           bp_flags[previous].state[side]==BP_LOSING))return previous;
    }
    int best=fallback;float rank=110;
    for(int k=0;k<32;k++){
        BPFlag *a=bp_flags+k;
        if(!a->valid || (!a->alert[side].directed && a->state[side]!=BP_LOSING) ||
           !bp_guarded(k,side))continue;
        float d=hypotf(vp[0]-a->pos[0],vp[2]-a->pos[2]);
        float cost=d+6*a->friends[side]-9*a->alert[side].contacts;
        if(bp_command[side].rescue==k)cost-=25;
        for(int i=0;i<H->botCount;i++)if(i!=driver && bp_armor_goal[i].side==side &&
           bp_armor_goal[i].flag==k && bp_armor_goal[i].until>H->frame)cost+=95;
        if(cost<rank){rank=cost;best=k;}
    }
    bp_armor_goal[driver].side=side;bp_armor_goal[driver].until=H->frame+90;
    bp_armor_goal[driver].flag=best==fallback?-1:best;
    return best;
}
static int bp_wing_order(int i,const float *p){
    BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);unsigned f=H->frame;
    BPWing *r=bp_wings+i;int side=s->team,engineer=(BOT_CLASS(i)&3)==1;
    if(!s->mobile || side<1 || side>2 || !g_nav || g_navBuilding || d->enemy ||
       d->manual || d->nact || g_hold[i] || g_inCover[i] || g_gliding[i] || g_rocketVeh[i] ||
       g_boardUntil[i] || g_giveOn[i] || g_reviving[i] || g_placeAt[i] || g_repVeh[i] ||
       g_nadeAt[i] || g_inject[i].n || g_aimPtOn[i] || bp_since_hit(i)<120 ||
       bp_rotate[i].phase || bp_reinforce[i] || (s->medic && (s->partner || s->human)) ||
       soldier_health(s->body)<50 || is_pilot_bot(i))return 0;
    if(r->body!=s->body || r->side!=side)*r=(BPWing){.body=s->body,.side=side};
    if(r->until){
        if(f<r->until && vehicle_valid(r->vehicle) && r->flag<g_flagN &&
           !flag_ours(r->flag,side) && bp_metres(p,r->goal)>4)
            return bp_retask(i,r->goal);
        r->until=0;r->next=f+150;return 0;
    }
    if(f<r->next || (f/15+i)%5)return 0;
    r->next=f+135;
    unsigned chance=bf_mix(f/150+i*527u+side*53u)%100;
    if(chance>=(engineer?85:32))return 0;
    float best=1e5f;int chosen=-1,flag=-1;float vp[3]={0};
    for(int j=0;j<H->botCount;j++){
        char *pl=H->bots[j],*v;
        if(bp_team[j].team!=side || !(v=player_vehicle(pl)) || rd32(pl+0x14e0)!=0 ||
           !vehicle_valid(v))continue;
        int kind=vehicle_kind(v);float q[3];
        if((kind!=VK_TANK && kind!=VK_IFV && kind!=VK_AA && kind!=VK_LIGHT) ||
           !vehicle_pos(v,q) || !sane_pos(q) || fabsf(p[1]-q[1])>6)continue;
        float dist=bp_metres(q,p);
        if(dist>65)continue;
        int k=bp_strategy_goal(side,bp_team[j].squad);
        if(bp_armor_goal[j].side==side && bp_armor_goal[j].until>f && bp_armor_goal[j].flag>=0)
            continue; /* the recall model budgets the interception screen */
        if(k<0 || !bp_flags[k].valid || bp_metres(p,bp_flags[k].pos)<20)continue;
        int count=0;
        for(int h=0;h<H->botCount;h++)count+=bp_wings[h].vehicle==v && bp_wings[h].until>f;
        if(count>=3)continue;
        float cost=dist+(s->squad==bp_team[j].squad?0:15)+8*count+(kind==VK_LIGHT?10:0);
        if(cost<best){chosen=j;flag=k;best=cost;memcpy(vp,q,12);}
    }
    if(chosen<0)return 0;
    float *target=bp_flags[flag].pos;
    float x=target[0]-vp[0],z=target[2]-vp[2],len=hypotf(x,z);
    if(len<12)return 0;
    x/=len;z/=len;
    float rank=-1e6f;
    for(int j=0;j<4;j++){
        float off=(j<2?13:21)*(((j+i)&1)?1:-1),lead=fminf(26,len*.64f);
        float a[]={vp[0]+lead*x+off*z,p[1],vp[2]+lead*z-off*x},q[3];
        if(!bp_side_node(p,a,q) || bp_metres(p,q)<7 || bp_metres(p,q)>52 ||
           bp_metres(q,target)>bp_metres(p,target)+1)continue;
        float eye[]={q[0],q[1]+1.3f,q[2]},end[]={q[0]+x*14,eye[1],q[2]+z*14};
        float value=(ray_hit(eye,end,NULL,NULL)?0:8)-.45f*bp_metres(p,q);
        if(value>rank){rank=value;memcpy(r->goal,q,12);}
    }
    if(rank<-1e5f)return 0;
    r->flag=flag;r->vehicle=player_vehicle(H->bots[chosen]);r->until=f+330;
    bot_log("combined: screen b=%d driver=%d flag=%d engineer=%d",i,chosen,flag,engineer);
    return bp_retask(i,r->goal);
}
