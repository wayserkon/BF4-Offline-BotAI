/* Main-thread observations, immutable after submission. Reserve one
   active squad on each objective before other squads consider a detour. */
typedef struct {
    char *body;unsigned until,serial;
    float p[3],blocked[3];
    int choice,side,squad,goal,role,wing;
} BPAMove;
static BPAMove bpa_move[MAX_BOTS];
static int bpa_objective(int i,const BPTeam *m){
    int k=bp_raid_goal(i);
    return k>=0?k:bp_strategy_goal(m->team,m->squad);
}
static int bpa_current(const BPAMove *r,const BPTeam *m){
    return r->until>H->frame && r->until-H->frame<=330 && r->serial==bpn_map.serial &&
           r->body==m->body && r->side==m->team && r->squad==m->squad &&
           r->goal==bpa_objective((int)(m-bp_team),m);
}
static void bpa_capture(int i,const float *p,BPAFront *s){
    *s=(BPAFront){0};
    BPTeam *self=bp_team+i;
    if(!bp_active || !self->mobile || self->team<1 || self->team>2 ||
       g_giveOn[i] || g_reviving[i] || g_repVeh[i] || g_boardUntil[i] || g_hold[i])return;
    unsigned f=H->frame;
    int sq=self->squad,flag=bpa_objective(i,self);
    int anchor=sq;unsigned priority=~0u;
    unsigned seed=(f/900)*1249u+431u*self->team+71u*(flag+1);
    s->enabled=1;s->roll=bf_mix(seed+1723u*(sq?sq:i+43))%100;
    s->side=self->team;s->squad=sq;s->goal=flag;
    s->siege=bp_siege_level(self->team);
    if(sq>0 && sq<=32 && flag>=0 && bp_flags[flag].valid){
        BotDrive *d=DRIVE(i);
        float *goal=bp_flags[flag].pos;
        /* Do not redirect a nearby emergency action or a retreat. */
        float away=hypotf(d->tx-goal[0],d->tz-goal[2]);
        if(away+5<hypotf(p[0]-goal[0],p[2]-goal[2]))
            s->role=bp_siege_role(self->team,sq);
        BPCorridor *march=bp_march_order(self->team,sq,flag);
        if(march && !d->manual && away<24 &&
           bp_metres(p,bp_flags[march->to].pos)>17 && away+5<bp_metres(p,goal))
            s->wing=bpn_wing(bp_flags[march->from].pos,bp_flags[march->to].pos,march->sign);
        BPBreakout *b=bp_breakout+self->team;
        if(s->role>=BP_SPLIT && b->wing[sq] && (unsigned)b->front<32 &&
           bp_flags[b->front].valid && hypotf(d->tx-goal[0],d->tz-goal[2])<24)
            s->wing=bpn_wing(b->origin,bp_flags[b->front].pos,b->wing[sq]);
        BPCorridor leg=bp_march[self->team][sq];int relay=0;
        const BPCorridor *local=s->role>=BP_SPLIT && away<24?bp_outer_order(i,flag):NULL;
        if(local){
            s->wing=bpn_wing(bp_flags[local->from].pos,bp_flags[local->to].pos,local->sign);
            relay=local->start==leg.start && local->end==leg.end;
        }else if(s->role>=BP_SPLIT && b->wing[sq] && b->front!=flag && away<24){
            BPCorridor next=leg;
            if(!next.start || next.goal!=flag || next.to==b->front)
                next=bp_march_leg(p[0],p[2],flag);
            if(next.start && next.end && next.to!=b->front){
                BPNWing axis=bpn_wing(bp_flags[next.from].pos,bp_flags[next.to].pos,b->wing[sq]);
                if(bpn_next_leg(&s->wing,&axis,p)){
                    s->wing=axis;relay=next.start==leg.start && next.end==leg.end;
                }
            }
        }
        if(s->wing.sign && s->wing.sign==leg.sign && leg.epoch && leg.goal==flag &&
           (!s->role || relay || b->front==leg.to)){
            s->epoch=leg.epoch;
            s->wing.altitude=leg.altitude;
            s->wing.baseY=s->role && !relay?b->origin[1]:bp_flags[leg.from].pos[1];
            s->wing.grade=(bp_flags[leg.to].pos[1]-s->wing.baseY)/s->wing.length;
            if(leg.join<0){
                int rank=0;
                for(int j=0;j<i;j++)rank+=bp_team[j].team==self->team && bp_team[j].squad==sq;
                s->wing.spacing=rank%2?5:-5;
            }
        }
        BPAMove *r=bpa_move+i;
        if(s->role>=BP_SPLIT && !r->wing && r->role==s->role && r->choice==BPA_DIVERT && bpa_current(r,self)){
            s->keepUntil=r->until;
            memcpy(s->blocked,r->blocked,12);memcpy(s->point,r->p,12);
        }
    }
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(m->team!=self->team || !m->mobile)continue;
        if(m->squad>0 && (flag>=0?bp_strategy_goal(self->team,m->squad)==flag:
           bp_metres(p,m->position)<30)){
            unsigned rank=bf_mix(seed+8731u*m->squad);
            if(rank<priority){priority=rank;anchor=m->squad;}
        }
        float range=bp_metres(p,m->position);
        if(j!=i && range<55 && s->allies<40 && !(s->role>=BP_SPLIT && m->squad==sq)){
            memcpy(s->ally[s->allies++],m->position,12);
            BPAMove *r=bpa_move+j;
            if(r->squad!=sq && s->allies<40 && bpa_current(r,m) &&
               (r->choice==BPA_DIVERT || (s->role && r->role && r->choice)))
                memcpy(s->ally[s->allies++],r->p,12);
        }
        if(s->fires<24 && range<52 && (bp_since_hit(j)<145 || DRIVE(j)->enemy))
            memcpy(s->fire[s->fires++],m->position,12);
        if(s->fires<24 && m->reported && f-m->reported<165 && bp_metres(p,m->contact)<55)
            memcpy(s->fire[s->fires++],m->contact,12);
    }
    s->anchor=!s->wing.sign && sq>0 && sq==anchor;
    for(int j=0;j<16 && s->smokes<12;j++){
        BFArea *z=bf_zones+j;
        if(z->kind==BF_SMOKE && f>=z->start && f<z->end && bp_metres(z->p,p)<55)
            memcpy(s->smoke[s->smokes++],z->p,12);
    }
}
static void bpa_commit(int i,const BPAFront *s){
    static unsigned next[MAX_BOTS];
    BPTeam *m=bp_team+i;BPAMove *r=bpa_move+i;
    BPCorridor *march=bp_march_order(m->team,m->squad,s->goal);
    if(!s->enabled || !s->choice || s->side!=m->team || s->squad!=m->squad ||
       s->goal!=bpa_objective(i,m) ||
       (!s->role && s->wing.sign && (!march || s->wing.sign!=march->sign)) ||
       (s->role && bp_siege_role(m->team,m->squad)!=s->role)){r->until=0;return;}
    int divert=s->role && s->choice==BPA_DIVERT;
    if(s->epoch && s->wingUsed && (unsigned)(s->squad-1)<32){
        BPLRun *run=&bpl_runs[s->side][s->squad];
        if(run->since==s->epoch && run->leg.sign==s->wingUsed)
            for(int j=0;j<run->count;j++)if(run->runner[j].slot==i && run->runner[j].body==m->body)
                run->applied=1;
    }
    *r=(BPAMove){.body=m->body,.side=m->team,.squad=m->squad,.choice=s->choice,
                  .until=divert?(s->keepUntil?s->keepUntil:H->frame+330):H->frame+188,
                  .serial=bpn_map.serial,.goal=s->goal,.role=s->role,.wing=s->wingUsed};
    memcpy(r->p,s->point,12);memcpy(r->blocked,s->blocked,12);
    if(bpg_trial || (s->role && !s->keepUntil) ||
       (s->wing.sign && (next[i]<=H->frame || next[i]-H->frame>420))){
        next[i]=H->frame+420;
        bot_log("lanes: choice=%d b=%d team=%d squad=%d flag=%d empty=%d risk=%.2f role=%d kept=%d gate=%.1f,%.1f,%.1f assigned=%d wing=%d",
                r->choice,i,r->side,r->squad,r->goal,s->unused,s->risk,r->role,
                !!s->keepUntil,r->p[0],r->p[1],r->p[2],s->wing.sign,s->wingUsed);
    }
}
static int bpa_pushing(int i){
    BPAMove *r=bpa_move+i;BPTeam *s=bp_team+i;
    if(!bpa_current(r,s) || g_hold[i] || DRIVE(i)->manual)return 0;
    if(r->choice==BPA_PUSH || r->choice==BPA_KEEP)return 1;
    /* A committed wing is an attack too. Do not screen a stale diversion
       after a new wave has changed this squad's assignment. */
    BPCorridor *march=bp_march_order(s->team,s->squad,r->goal);
    if(!r->role)return r->choice==BPA_DIVERT && march && march->sign==r->wing;
    const BPCorridor *local=bp_outer_order(i,r->goal);
    return r->choice==BPA_DIVERT && r->wing && (unsigned)(s->team-1)<2 &&
           (unsigned)(s->squad-1)<32 && bp_siege_role(s->team,s->squad)>=BP_SPLIT &&
           (local?local->sign:bp_breakout[s->team].wing[s->squad])==r->wing;
}
