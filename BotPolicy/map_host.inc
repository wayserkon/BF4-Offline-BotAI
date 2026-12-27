/* Existing spotting components are read in a small round-robin budget.
   Record positions only for a valid team spot with time left. */
typedef struct {
    char *entity,*comp,*owner;
    unsigned tried,until,recorded;
    int team,armor,assigned;
    float pos[3];
} BPMarker;
static BPMarker bp_marks[128];
static int bp_mark_count;
/* A host-confirmed spot is team scoped. Keep a short-lived snapshot if
   this build doesn't expose an identifiable spotter on subsequent ticks. */
static BPMarker bp_events[64];
static void bp_spot_confirmed(char *by,char *target,char *entity,char *comp){
    float ttl;int team=player_team(by);
    if(team<1 || team>2 || player_team(target)!=3-team || !entity ||
       !safe_read(comp+0x78,&ttl,4) || !(ttl>0 && ttl<=12))return;
    int slot=0;
    for(int j=0;j<64;j++){
        if(bp_events[j].owner==target || !bp_events[j].owner){slot=j;break;}
        if(bp_events[j].until<bp_events[slot].until)slot=j;
    }
    BPMarker m={.owner=target,.entity=entity,.comp=comp,.team=team,
        .armor=player_vehicle(target)==entity,.until=H->frame+(unsigned)(ttl*60)};
    if(m.armor?!vehicle_pos(entity,m.pos):!safe_read(entity+OFF_SOLDIER_POS,m.pos,12))return;
    if(!sane_pos(m.pos))return;
    m.recorded=H->frame;
    bp_events[slot]=m;
    for(int k=0;k<bp_mark_count;k++)
        if(bp_marks[k].owner==target && bp_marks[k].entity==entity){bp_marks[k]=m;break;}
}
static void bp_mark_sample(void){
    static char *roster[128];static int n;
    static unsigned prev;
    if(H->frame-prev>=30 || !n){
        n=all_players(roster,128);if(n<0||n>128)n=0;
        bp_mark_count=n;prev=H->frame;
    }
    for(int k=H->frame%30;k<n;k+=30){
        BPMarker *m=bp_marks+k;char *pl=roster[k];
        char *veh=player_vehicle(pl),*ent=veh?veh:player_soldier(pl);
        if(m->entity!=ent || m->owner!=pl)*m=(BPMarker){.entity=ent,.owner=pl};
        m->until=0;
        if(!ent)continue;
        if(!m->comp || rd64(m->comp)!=(uint64_t)EXE(0x01d8e920)){
            if(m->tried && H->frame-m->tried<280)continue;
            m->tried=H->frame;m->comp=spot_component(ent);
        }
        char *c=m->comp;float ttl=0;
        if(!c || !safe_read(c+0x78,&ttl,4) || !(ttl>0 && ttl<=12))continue;
        uintptr_t who=(uintptr_t)rd64(c+0x88);
        int team=player_team(pl),side=0;
        if(team!=1 && team!=2)continue;
        for(int q=0;q<n;q++){
            uintptr_t p=(uintptr_t)roster[q];
            if(who==p || (who&~(uintptr_t)3)==p+0x13d0){
                side=player_team(roster[q]);break;
            }
        }
        if(side!=3-team){
            for(int j=0;j<64;j++){
                BPMarker *event=bp_events+j;
                if(event->owner!=pl || event->entity!=ent || event->comp!=c ||
                   event->until<=H->frame || event->team!=3-team)continue;
                m->team=event->team;m->armor=event->armor;
                memcpy(m->pos,event->pos,12);m->recorded=event->recorded;m->until=event->until;break;
            }
            continue;
        }
        if(veh?!vehicle_pos(veh,m->pos):!safe_read(ent+OFF_SOLDIER_POS,m->pos,12))continue;
        if(!isfinite(m->pos[0]+m->pos[1]+m->pos[2]))continue;
        m->team=side;m->armor=veh!=NULL;m->recorded=H->frame;
        m->until=H->frame+(unsigned)fminf(31,ttl*60);
    }
}
static BPMapOrder bp_read_map(int i,const float *pos,float *goal){
    BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);unsigned f=H->frame;
    if(d->reloadUntil>f || bp_react[i].lookAt+bp_react[i].lookFor>f || !s->body)return BP_STAY;
    BPMarker *m=NULL;float best=1e6f;
    for(int k=0;k<bp_mark_count;k++){
        BPMarker *p=bp_marks+k;
        if(p->team!=s->team || p->until<=f || fabsf(p->pos[1]-pos[1])>9)continue;
#ifdef BF_FIELD
        if(!p->armor && bpu_skip(i,p->pos))continue;
#endif
        float dist=bp_metres(pos,p->pos);
        if(dist<2 || dist>75)continue;
        float score=dist+11*p->assigned;
        if(score<best){best=score;m=p;}
    }
    if(!m)return BP_NO_MARK;
    char *pl=H->bots[i];
    int rocket=m->armor && (kit_gadget_action(pl,"/u_rpg7")||kit_gadget_action(pl,"/u_smaw"));
    float dx=m->pos[0]-pos[0],dz=m->pos[2]-pos[2],dist=hypotf(dx,dz);
    if(dist<2)return BP_STAY;
    int at_flag=0;
    if(g_secFlag[i]>=0 && g_secFlag[i]<g_flagN){
        float flag[3];at_flag=flag_pos(g_secFlag[i],flag) && bp_metres(flag,m->pos)<26;
    }
    int nearby=0;
    for(int j=0;j<H->botCount;j++){
        BPTeam *mate=bp_team+j;
        if(j!=i && mate->mobile && mate->team==s->team && bp_metres(mate->position,m->pos)<13)nearby++;
    }
    float hp=soldier_health(s->body);
    BPMapOrder order=bp_map_order(dist,hp,0,s->front,s->medic,
                m->armor,rocket,m->assigned>=2 || nearby>=3,at_flag,(i*7u+s->squad*13u+f/480));
#ifdef BP_ADVISOR
    if(s->front && !s->medic && hp>=46 && !m->armor && dist>=9 && (at_flag || dist<=46)
       && nearby<3 && m->assigned<2)
        order=bp_suggest(i,m->entity,BP_AD_MARK,(f-m->recorded)/160.f,dist,hp,nearby,at_flag,order);
#ifdef BF_FIELD
    int style=bf_style(i,s->team);
    if(order==BP_PUSH && !m->armor && !at_flag && !s->medic){
        if(style==BF_HOLD && dist>19)order=BP_WATCH;
        if(style==BF_FLANK && dist>11 && nearby)order=BP_FLANK;
    }
#endif
#endif
    if(!s->mapLog || f-s->mapLog>450){
        static const char *names[]={"stay","watch","push","flank","avoid"};
        bot_log("policy: map bot=%d order=%s range=%.0f armor=%d",i,names[order],dist,m->armor);
        s->mapLog=f;
    }
    if(order==BP_WATCH){
        BPReact *b=bp_react+i;
        if(f>=b->nextListen && !s->medic){
            b->bearing=atan2f(dx,dz);b->lookAt=f+8;b->lookFor=41;b->nextListen=f+165;
            b->elevation=atan2f(m->pos[1]-pos[1],fmaxf(4,dist));
        }
    }
    if(order==BP_PUSH||order==BP_FLANK||order==BP_AVOID){
        float side=order==BP_FLANK?((i&1)?7:-7):0;
        float stop=order==BP_AVOID?dist+7:5;
        goal[0]=m->pos[0]+(dz*side-dx*stop)/dist;
        goal[2]=m->pos[2]-(dx*side+dz*stop)/dist;
        goal[1]=order==BP_AVOID?pos[1]:m->pos[1];
        if(order!=BP_AVOID)m->assigned++;
    }
    return order;
}
