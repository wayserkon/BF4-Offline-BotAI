/* One pending delivery per resource for the single offline client. Team
   broadcasts fan out into many identical engine orders; collapse them here. */
typedef struct {
    char *client,*life;
    unsigned since,next,quiet;
    int last,tries;
    unsigned watch,locateUntil;
    float before;
    int retried;
    char *only;
    int located;
} BFTicket;
static BFTicket bf_ticket[3];
static int bf_wants_location(BFTicket *t,unsigned f){
    return !t->only && !t->located && (t->since || t->watch ||
        (t->locateUntil>f && t->locateUntil-f<=1500));
}
/* Native supply requests list each listener, including allies who
   cannot supply that item. Only a directed chat command should make
   an individual the sole eligible responder. Leave other orders intact. */
static void bf_native_order(char *from,char *to,unsigned type){
    if(!from || (unsigned)g_ordN>=sizeof g_ord/sizeof g_ord[0])return;
    if(type==ORD_NEED_AMMO || type==ORD_NEED_MEDIC){
        to=NULL;
        for(int k=0;k<g_ordN;k++)
            if(g_ord[k].from==from && !g_ord[k].to && g_ord[k].type==type)return;
    }
    g_ord[g_ordN].from=from;g_ord[g_ordN].to=to;g_ord[g_ordN].type=type;g_ordN++;
}
static int bf_supply_entry(char *pl,int slot){
    return gear_entry(pl,kClassGear[slot][0]);
}
static int bf_priority_order(int k){
    int type=g_ord[k].type;
    if(!g_ord[k].from || (type!=ORD_NEED_AMMO && type!=ORD_NEED_MEDIC))return 0;
    int id=bot_index(g_ord[k].from);
#if BF_LEAGUE && BF_PROXY >= 0
    if(id==BF_PROXY && GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0))return 1;
#endif
    return id<0;
}
static int bf_member(char *who){
    char *pl[128];int n=all_players(pl,128);
    if(n<1 || n>128)return 0;
    for(int j=0;j<n;j++)if(pl[j]==who)return 1;
    return 0;
}
static float bf_ticket_level(BFTicket *t,int kind){
    if(kind==2)return soldier_health(t->life);
    int mag,left;
    return bf_primary(t->client,&mag,&left)?mag+left:-1;
}
/* A cancellable AI-to-AI delivery must still be on the way, not already
   dropping its bag or attending to a critical casualty. */
static int bf_redirect(int j,int kind){
    BFJob *a=bf_jobs+j;BotDrive *d=DRIVE(j);
    if(!g_giveOn[j] || !g_give[j].walking || a->kind!=kind ||
       !a->client || a->client==bf_ticket[kind].client || bot_index(a->client)<0 ||
       !bf_member(a->client) || player_soldier(a->client)!=a->life || !a->life ||
       d->manual || d->enemy || d->nact || g_placeAt[j] || g_inCover[j] || g_gliding[j] ||
       g_boardUntil[j] || g_inject[j].n || player_vehicle(H->bots[j]) ||
       H->frame<d->reloadUntil || H->frame<bf_drop[j] ||
       (g_hitAt[j] && H->frame-g_hitAt[j]<=100))return 0;
    if(kind==2 && soldier_health(a->life)<35)return 0;
    float from[3],to[3];
    char *giver=player_soldier(H->bots[j]);
    return giver && giver==a->giver && safe_read(giver+OFF_SOLDIER_POS,from,12) &&
           safe_read(a->life+OFF_SOLDIER_POS,to,12) && hypotf(to[0]-from[0],to[2]-from[2])>8;
}
static void bf_priority_done(int b){
    BFJob *job=bf_jobs+b;
    BFTicket *t=bf_ticket+job->kind;
    if(t->client!=job->client || t->life!=job->life || !t->since)return;
    bot_log("assist: drop kind=%d wait=%u tries=%d",job->kind,H->frame-t->since,t->tries);
    t->since=0;t->quiet=H->frame+180;
    t->before=bf_ticket_level(t,job->kind);t->watch=H->frame+(job->kind==1?240:390);
    /* Local supply scans can be 20-22 s apart. Keep a single hint
       eligible for one scan, without reserving or delaying a giver. */
    if(job->kind==1 && !t->only && !t->located)t->locateUntil=H->frame+1500;
}
static void bf_priority(void){
    unsigned f=H->frame;
    for(int k=0;k<g_ordN;k++){
        if(!bf_priority_order(k))continue;
        int kind=g_ord[k].type==ORD_NEED_AMMO?1:2;
        BFTicket *t=bf_ticket+kind;
        char *who=g_ord[k].from;
        if(!bf_member(who))continue;
        char *only=g_ord[k].to;
        if(only && (!bf_member(only) || bot_index(only)<0 || player_team(only)!=player_team(who)))continue;
        char *life=player_soldier(who);
        if(!life || player_vehicle(who))continue;
        if(t->client==who && t->life==life && (t->since || f<t->quiet))continue;
        int last=t->client==who && t->life==life && t->watch?t->last:-1;
        *t=(BFTicket){.client=who,.life=life,.since=f,.next=f,.last=last,.only=only};
        bf_signal(player_team(who),kind==1?2:0,1);
        bot_log("assist: request kind=%d proxy=%d directed=%d",kind,bot_index(who)>=0,only!=NULL);
    }
    for(int kind=1;kind<=2;kind++){
        BFTicket *t=bf_ticket+kind;
        if(t->watch && !(f%15)){
            if(!bf_member(t->client) || player_soldier(t->client)!=t->life || player_vehicle(t->client))
                t->watch=t->locateUntil=0;
            else {
                float level=bf_ticket_level(t,kind);
                if(t->before>=0 && level>t->before+.5f){
                    bot_log("assist: gain kind=%d",kind);t->watch=t->locateUntil=0;
                }else if(f>=t->watch){
                    t->watch=0;
                    if(kind==1 && !t->retried && t->before>=0 && level>=0 && t->tries<4){
                        t->retried=1;t->since=t->next=f;
                        bot_log("assist: retry ammo unconfirmed b=%d",t->last);
                    }
                }
            }
        }
        if(!t->since || f<t->next)continue;
        t->next=f+30;
        char *who=t->client;
        if(!bf_member(who) || player_soldier(who)!=t->life || player_vehicle(who)){
            t->since=t->locateUntil=0;continue;
        }
        if(bf_claimed(who,kind))continue;
        if(f-t->since>(kind==1?1680u:720u) || t->tries>=4){
            bot_log("assist: expired kind=%d tries=%d",kind,t->tries);
            t->since=0;continue;
        }
        float p[3];
        if(!safe_read(t->life+OFF_SOLDIER_POS,p,12))continue;
        int team=player_team(who),squad=player_squad(who);
        if(team!=1 && team!=2)continue;
        int carrier=-1,action=0,slot=kind==1?2:0,nearby=0,free=0,equipped=0,dry=0;
        float best=1e6f,nearest=1e6f,distance=0;
        for(int j=0;j<H->botCount;j++){
            char *pl=H->bots[j],*so=player_soldier(pl);float q[3];
            if(t->only && t->only!=pl)continue;
            if(!so || who==pl || player_team(pl)!=team || player_vehicle(pl) ||
               !safe_read(so+OFF_SOLDIER_POS,q,12))continue;
            int a=bf_supply_entry(pl,slot);
            if(a!=13 && a!=14)continue;
            equipped++;
            if(!bf_gadget_count(pl,a)){dry++;continue;}
            float r=hypotf(q[0]-p[0],q[2]-p[2]),dy=fabsf(p[1]-q[1]);
            nearest=fminf(nearest,hypotf(r,dy));
            if(!(r<=(kind==1?108.f:60.f) && dy<=(kind==1?12.f:3.f)))continue;
            nearby++;
            if(!bf_giver(j) && !bf_redirect(j,kind))continue;
            free++;
            int ready=bf_in_zone(q,p),clear=r<=16 && bf_handoff(q,p);
            if((ready || r<=5) && (!ready || !clear))continue;
            float cost=r+dy*3+(t->last==j?70:0)+(squad>0 && player_squad(pl)==squad?0:3)+(g_giveOn[j]?8:0);
            if(kind==1 && kit_gadget_action(pl,"ammobag")==a)cost-=4;
            if(kind==1 && bf_ammo_run[j].until>f && bf_ammo_run[j].body==so)cost-=8;
            if(ready)cost-=5;
            else if(r<=16 && !clear)cost+=12;
            if(cost<best){carrier=j;action=a;best=cost;distance=r;}
        }
        if(carrier<0){
            if((f-t->since)%180==0)
                bot_log("assist: waiting kind=%d nearby=%d free=%d equipped=%d dry=%d nearest=%.1f",
                        kind,nearby,free,equipped,dry,nearest<1e6f?nearest:-1);
            continue;
        }
        int j=carrier;
        /* At distance, approach through ordinary navigation. Keep the
           weapon and the combat controller available until close. */
        if(kind==1 && distance>32.f && !g_giveOn[j] && !g_hold[j]){
            BFApproach *r=bf_ammo_run+j;
            if(f>=r->until)bot_log("assist: approach b=%d range=%.1f",j,distance);
            r->body=player_soldier(H->bots[j]);r->until=f+75;
            memcpy(r->goal,p,12);
            continue;
        }
        if(kind==1)bf_ammo_run[j].until=0;
        char name[40];player_name(who,name,sizeof name);
        if(!name[0] || strlen(name)>=sizeof g_give[j].who)continue;
        if(g_giveOn[j]){
            bf_end_give(j);
            bot_log("assist: redirect kind=%d b=%d",kind,j);
        }
        bf_save_route(j);
        bf_jobs[j]=(BFJob){who,t->life,player_soldier(H->bots[j]),kind,f,f,1e6f};
        g_giveOn[j]=1;g_give[j].bot=j;g_give[j].act=action;
        g_give[j].walking=1;g_give[j].at=f;
        snprintf(g_give[j].who,sizeof g_give[j].who,"%s",name);
        BotDrive *d=DRIVE(j);
        d->on=1;d->mode=2;snprintf(d->follow,sizeof d->follow,"%s",name);
        t->last=j;t->tries++;
#ifdef BF_FIELD
        br_ack(j,who,1);
#endif
        bot_log("assist: assign kind=%d b=%d wait=%u attempt=%d",kind,j,f-t->since,t->tries);
    }
}

/* Only hold our own input. Do not lock movement, view or the combat AI.
   The throw slot needs a return to primary, the quick slot does not. */
static void bf_press(int i,unsigned key){
    g_inject[i].hash[0]=key;g_inject[i].val[0]=1;g_inject[i].n=1;
    DRIVE(i)->swapAt=H->frame;
    bf_pulse[i]=(BFPulse){player_soldier(H->bots[i]),H->frame,key};
}
static void bf_release_input(int i){
    BFPulse *p=bf_pulse+i;BotDrive *d=DRIVE(i);
    if(!p->key)return;
    if(d->swapAt!=p->at || (g_inject[i].n &&
       (g_inject[i].n!=1 || g_inject[i].hash[0]!=p->key))){p->key=0;return;}
    int cancel=d->manual || g_reviving[i] || g_placeAt[i] || g_boardUntil[i] ||
       player_soldier(H->bots[i])!=p->life || player_vehicle(H->bots[i]);
    unsigned age=H->frame-p->at;
    if(!cancel && !d->enemy && age<(p->key==IN_PRIMARY?18:25))return;
    g_inject[i].n=0;
    if(!cancel && p->key==IN_THROW_GADGET2){
        if(!d->enemy && age<40)return;
        bf_press(i,IN_PRIMARY);
    }else p->key=0;
}
static void bf_delivery_tick(void){
    for(int b=0;b<H->botCount;b++){
        bf_release_input(b);
        if(!g_giveOn[b])continue;
        int status=bf_continue(b);
        if(status==2)continue;
        BFJob *a=bf_jobs+b;
        if(status==1 && (g_give[b].act==13 || g_give[b].act==14)){
            if(bf_gadget_count(H->bots[b],g_give[b].act)==0){
                bf_end_give(b);continue;
            }
            bf_priority_done(b);
            int j=bot_index(a->client);
            bf_observe(j,a->kind);bf_drop[b]=H->frame+335;
            bf_press(b,g_give[b].act==14?IN_THROW_GADGET2:IN_QUICK_GADGET1);
            bot_log("field: delivery b=%d recipient=%d kind=%d moving=%d slot=%d",b,j,a->kind,
                    DRIVE(b)->fwd>.25f,g_give[b].act);
        }else bot_log("field: cancelled b=%d result=%d age=%u",b,status,H->frame-a->since);
        bf_end_give(b);
    }
}
