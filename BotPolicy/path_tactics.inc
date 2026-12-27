/* Only snapshot input and frozen weights are used here. The game thread
   has filtered observations for affiliation and age before publication. */
static inline float bpn_dist(const float *a,const float *b){
    float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];return sqrtf(x*x+y*y+z*z);
}
static int bpn_assess(const BPNMap *m,BPNScene *s){
    BPNReach r;
    if(!s->allies || bpn_reach(m,s->root,&r)<12)return 0;
    float da=bpn_dist(s->p,s->flags[0]),db=bpn_dist(s->p,s->flags[1]),gap=1e6f,danger=41;
    for(int k=0;k<s->allies;k++){
        float d=bpn_dist(s->p,s->ally[k]);
        if(d<gap){gap=d;memcpy(s->friendPos,s->ally[k],12);}
    }
    s->reported=0;
    for(int k=0;k<s->reports;k++){
        float d=bpn_dist(s->p,s->report[k]);
        if(d<danger){danger=d;s->reported=1;memcpy(s->dangerPos,s->report[k],12);}
    }
    int chosen[12],vertical[2]={-1,-1};float value[2]={-1e6f,-1e6f};
    unsigned seed=s->seed;
    int rendezvous=-1;
    float closest=1e6f;
    for(int k=0;k<r.n;k++){
        seed=seed*1664525u+1013904223u;
        int slot=k<12?k:1+(int)((seed>>8)%k);
        if(slot<12)chosen[slot]=k;
        if(s->regroup && r.depth[k]>=2 && bpn_degree(m->v[r.id[k]].links)>=3){
            float q[3];bpn_pos(m,r.id[k],q);
            float cost=bpn_dist(q,s->meeting)+.18f*m->step*r.depth[k]+
                .45f*fabsf(q[1]-s->meeting[1]);
            if(cost<closest){closest=cost;rendezvous=k;}
        }
        float h=m->v[r.id[k]].y-s->p[1];
        if(fabsf(h)<2.6f)continue;
        int dir=h<0;float q[3];bpn_pos(m,r.id[k],q);
        float priority=da-bpn_dist(q,s->flags[0])-.36f*r.depth[k]+.52f*bpn_degree(m->v[r.id[k]].links);
        if(priority>value[dir]){value[dir]=priority;vertical[dir]=k;}
    }
    if(rendezvous>=0)chosen[9]=rendezvous;
    for(int k=0;k<2;k++)if(vertical[k]>=0){
        int present=0;for(int j=1;j<12;j++)present|=chosen[j]==vertical[k];
        if(!present)chosen[10+k]=vertical[k];
    }
    for(int k=0;k<12;k++){
        int id=r.id[chosen[k]];
        s->node[k]=id;
        float q[3],z[16];bpn_pos(m,id,q);
        float d=bpn_dist(q,s->flags[0]),e=bpn_dist(q,s->flags[1]);
        z[0]=(da-d)/20;z[1]=(db-e)/20;z[2]=d/48;z[3]=e/70;
        z[4]=(q[1]-s->p[1])/7;z[5]=r.depth[chosen[k]]*m->step/22;
        z[6]=bpn_degree(m->v[id].links)/8.f;z[7]=bpn_dist(q,s->friendPos)/28;
        z[8]=s->reported?(danger-bpn_dist(q,s->dangerPos))/20:0;
        z[9]=s->hp/100;z[10]=s->owner[0];z[11]=s->owner[1];z[12]=s->crowd;
        z[13]=s->reported;z[14]=s->reported?danger/40:0;z[15]=gap/28;
        for(int j=0;j<16;j++)z[j]=fmaxf(-1,fminf(1,z[j]));
        float quality[3];bpn_quality(m,id,quality);
        float terrain[BPT_OUT];bpt_predict(m,id,terrain);
        for(int j=0;j<3;j++)quality[j]=.45f*quality[j]+.55f*terrain[j];
        float dy=s->flags[0][1]-q[1],gain=fabsf(s->flags[0][1]-s->p[1])-fabsf(dy);
        float level=fabsf(dy)>2.5f?quality[dy>0?1:2]:0;
        float crowd=0;
        for(int j=0;j<s->allies;j++){
            float dist=bpn_dist(q,s->ally[j]);
            if(dist<3)crowd+=(3-dist)/3;
        }
        s->score[k]=sp_eval(z)+.52f*(quality[0]-.5f)+.42f*level+
            .62f*fmaxf(-1,fminf(1,gain/4))-.25f*fminf(2,crowd)+
            .13f*terrain[3]*(s->reported || crowd>1)+.11f*terrain[4]*(dy< -1.5f);
        if(!isfinite(s->score[k]))return 0;
    }
    return 1;
}
static int bpn_scene(int i,int a,int b,int root,const float *p,unsigned seed,
                     int *nodes,float *prob){
    BPNSlot *s=bpn_tactics+i;BPNTask *t=&s->task;BPNScene *z=&t->scene;
    BPTeam *self=bp_team+i;
    LONG state=InterlockedCompareExchange(&t->state,0,0);
    if(state==1)return -1;
    if(state==2){
        InterlockedExchange(&t->state,0);
        if(t->result && bpn_fresh(s,self->body,p,31) && s->side==self->team &&
           s->sq==self->squad && s->flag[0]==a && s->flag[1]==b &&
           z->owner[0]==sp_control(a,self->team) && z->owner[1]==sp_control(b,self->team) &&
           fabsf(z->hp-soldier_health(self->body))<20){
            memcpy(nodes,z->node,sizeof z->node);memcpy(prob,z->score,sizeof z->score);
            bpn_orders++;return 1;
        }
        bpn_skip++;
        if(H->frame-t->at<=31)return 0;
    }
    s->side=self->team;s->sq=self->squad;s->life=self->body;memcpy(s->origin,p,12);
    s->flag[0]=a;s->flag[1]=b;
    z->seed=seed;z->root=root;z->hp=soldier_health(self->body);
    z->owner[0]=sp_control(a,s->side);z->owner[1]=sp_control(b,s->side);
    z->crowd=bp_flags[a].close[s->side]/3.f;
    memcpy(z->p,p,12);memcpy(z->flags[0],bp_flags[a].pos,12);memcpy(z->flags[1],bp_flags[b].pos,12);
    z->allies=z->reports=z->regroup=0;
    for(int j=0;j<H->botCount;j++){
        BPTeam *ally=bp_team+j;
        if(!ally->mobile || ally->team!=self->team)continue;
        if(j!=i)memcpy(z->ally[z->allies++],ally->position,12);
#ifdef BP_ROUTE_FIELD
        if(j!=i && ally->squad==self->squad && bpf_reunion(i,j) && DRIVE(j)->mode==3 &&
           bp_metres(p,ally->position)<49){
            BotDrive *d=DRIVE(j);
            float dx=d->tx-ally->position[0],dz=d->tz-ally->position[2];
            float t=d->enemy?0:fminf(1,7/fmaxf(1,hypotf(dx,dz)));
            z->meeting[0]=ally->position[0]+t*dx;
            z->meeting[1]=ally->position[1];
            z->meeting[2]=ally->position[2]+t*dz;
            z->regroup=isfinite(z->meeting[0]+z->meeting[2]);
        }
#endif
        if(ally->reported && H->frame-ally->reported<=180)memcpy(z->report[z->reports++],ally->contact,12);
    }
    bpn_post(t,1);return -1;
}
