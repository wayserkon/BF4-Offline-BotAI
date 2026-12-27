/* Main-thread observations, immutable after submission. Reserve one
   active squad on each objective before other squads consider a detour. */
typedef struct {char *body;unsigned until;float p[3];int choice,side,squad,goal;} BPAMove;
static BPAMove bpa_move[MAX_BOTS];
static void bpa_capture(int i,const float *p,BPAFront *s){
    *s=(BPAFront){0};
    BPTeam *self=bp_team+i;
    if(!bp_active || !self->mobile || self->team<1 || self->team>2 ||
       g_giveOn[i] || g_reviving[i] || g_repVeh[i] || g_boardUntil[i] || g_hold[i])return;
    unsigned f=H->frame;
    int sq=self->squad,flag=bp_strategy_goal(self->team,sq);
    int anchor=sq;unsigned priority=~0u;
    unsigned seed=(f/900)*1249u+431u*self->team+71u*(flag+1);
    s->enabled=1;s->roll=bf_mix(seed+1723u*(sq?sq:i+43))%100;
    for(int j=0;j<H->botCount;j++){
        BPTeam *m=bp_team+j;
        if(m->team!=self->team || !m->mobile)continue;
        if(m->squad>0 && (flag>=0?bp_strategy_goal(self->team,m->squad)==flag:
           bp_metres(p,m->position)<30)){
            unsigned rank=bf_mix(seed+8731u*m->squad);
            if(rank<priority){priority=rank;anchor=m->squad;}
        }
        float range=bp_metres(p,m->position);
        if(j!=i && range<55 && s->allies<40){
            memcpy(s->ally[s->allies++],m->position,12);
            BPAMove *r=bpa_move+j;
            if(r->body==m->body && r->side==m->team && r->until>f && r->choice==BPA_DIVERT &&
               r->squad!=sq && s->allies<40)memcpy(s->ally[s->allies++],r->p,12);
        }
        if(s->fires<24 && range<52 && (bp_since_hit(j)<145 || DRIVE(j)->enemy))
            memcpy(s->fire[s->fires++],m->position,12);
        if(s->fires<24 && m->reported && f-m->reported<165 && bp_metres(p,m->contact)<55)
            memcpy(s->fire[s->fires++],m->contact,12);
    }
    s->anchor=sq>0 && sq==anchor;
    for(int j=0;j<16 && s->smokes<12;j++){
        BFArea *z=bf_zones+j;
        if(z->kind==BF_SMOKE && f>=z->start && f<z->end && bp_metres(z->p,p)<55)
            memcpy(s->smoke[s->smokes++],z->p,12);
    }
}
static void bpa_commit(int i,const BPAFront *s){
    BPTeam *m=bp_team+i;BPAMove *r=bpa_move+i;
    if(!s->enabled || !s->choice){r->until=0;return;}
    *r=(BPAMove){.body=m->body,.side=m->team,.squad=m->squad,.choice=s->choice,
                  .until=H->frame+188,.goal=bp_strategy_goal(m->team,m->squad)};
    memcpy(r->p,s->point,12);
    if(bpg_trial)bot_log("lanes: choice=%d b=%d team=%d squad=%d flag=%d empty=%d risk=%.2f",
                        r->choice,i,r->side,r->squad,r->goal,s->unused,s->risk);
}
static int bpa_pushing(int i){
    BPAMove *r=bpa_move+i;BPTeam *s=bp_team+i;
    return r->until>H->frame && (r->choice==BPA_PUSH || r->choice==BPA_KEEP) &&
        r->body==s->body && r->side==s->team && r->squad==s->squad &&
        r->goal==bp_strategy_goal(s->team,s->squad) && !g_hold[i] && !DRIVE(i)->manual;
}
