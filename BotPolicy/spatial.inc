/* Experimental independent waypoint policy. No tactical classes or goal bonuses. */
#include "spatial_weights.h"
typedef struct {
    unsigned start;
    char *body,*flag[2];
    int side,idx[2],first,contact,arrived,changed;
    float hp,goal[3],origin;
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
    BPChoice formation;
    float distance;
    int pair,squad,wasSplit;
    char *mate;
    float separation,mateHealth,atMove;
#endif
#ifdef BF_DUEL
    float pos[3],da,db;
#endif
} SpMove;
static SpMove sp_move[MAX_BOTS];
static unsigned sp_after[MAX_BOTS];
static float sp_eval(const float *x){
    float z=0;
    for(int j=0;j<24;j++){
        float h=sp_w[384+j];
        for(int k=0;k<16;k++)h+=x[k]*sp_w[k*24+j];
        z+=tanhf(h)*sp_w[408+j];
    }
    return z;
}
static int sp_control(int k,int side){
    return flag_ours(k,side)?1:flag_ours(k,3-side)?-1:0;
}
#ifdef BP_JOBS
#include "path_tactics.inc"
#endif
static void sp_watch(int i,unsigned f){
    SpMove *r=sp_move+i;if(!r->start)return;
    BPTeam *s=bp_team+i;
    int lost=s->body!=r->body || s->team!=r->side || !s->mobile;
    /* An urgent response supersedes the sampled move. Do not attribute
       the outcome of a different assignment to the spatial learner. */
    int invalid=bp_recall[i]!=0;
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
    if(!lost && (g_reviving[i] || g_giveOn[i] || g_boardUntil[i] || g_repVeh[i] ||
       DRIVE(i)->manual || (bpr_walk[i].active && H->frame-bpr_walk[i].active<15) ||
       (f-r->start<162 && !DRIVE(i)->enemy && !r->arrived &&
        hypotf(DRIVE(i)->tx-r->goal[0],DRIVE(i)->tz-r->goal[2])>4)))r->formation.valid=0;
#endif
    for(int k=0;k<2;k++)if(!bp_flags[r->idx[k]].valid || bp_flags[r->idx[k]].identity!=r->flag[k])invalid=1;
    if(!lost){
        if(DRIVE(i)->enemy)r->contact=1;
        if(bp_metres(s->position,r->goal)<3 && fabsf(s->position[1]-r->goal[1])<1.65f)r->arrived=1;
        float dy=r->goal[1]-r->origin;
        if(fabsf(dy)>=2.6f && (s->position[1]-r->origin)*(dy>0?1:-1)>=2.4f)r->changed=1;
    }
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
    if(!lost && r->formation.valid && r->atMove<0 && (r->arrived || f-r->start>=162) &&
       (unsigned)r->pair<H->botCount && bp_team[r->pair].body==r->mate && bp_team[r->pair].mobile)
        r->atMove=bp_metres(s->position,bp_team[r->pair].position);
#endif
    if(!lost && !invalid && f-r->start<360)return;
    float damage=lost?1:bf_unit((r->hp-soldier_health(s->body))/100);
    int after=invalid?r->first:sp_control(r->idx[0],r->side)+sp_control(r->idx[1],r->side);
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
    if(!invalid && r->formation.valid){
        float progress=lost?0:bf_unit((r->distance-bp_metres(r->goal,s->position))/fmaxf(4,r->distance));
        float value=.40f*(r->arrived?1:progress)+.22f*r->contact+
                    .23f*(1-damage)+.15f*(after>r->first);
        int j=r->pair;
        if(!lost && (unsigned)j<H->botCount && r->mate && bp_team[j].body==r->mate &&
           bp_team[j].team==r->side && bp_team[j].squad==r->squad && s->squad==r->squad && bp_team[j].mobile){
            float now=bp_metres(s->position,bp_team[j].position);
            float end=r->atMove<0?now:r->atMove;
            float group=.65f*bf_unit((r->separation-end+3)/9)+.35f*bf_unit((r->separation-now+3)/12);
            float protected=1-bf_unit((r->mateHealth-soldier_health(r->mate))/80);
            float support=DRIVE(j)->enemy && r->contact && now<24;
            value=.69f*value+.10f*protected+.06f*support+.15f*(r->formation.join?group:bf_unit(end/13));
            if(bpf_trial)bot_log("formation: pair b=%d peer=%d join=%d priorSplit=%d from=%.1f to=%.1f move=%.1f",
                i,j,r->formation.join,r->wasSplit,r->separation,now,end);
        }
        bpf_feedback(&r->formation,lost?0:value);
    }
#endif
#ifdef BF_DUEL
    if(!invalid){
        const float *q=lost?r->pos:s->position;
        bot_log("duel %u %d %d %d %.3f %.3f %.3f %.3f %d %d %.4f %d",r->start,i,r->side,
            duel_original(i),bp_metres(q,r->pos),r->da-bp_metres(q,bp_flags[r->idx[0]].pos),
            r->db-bp_metres(q,bp_flags[r->idx[1]].pos),q[1]-r->origin,r->contact,lost,damage,after-r->first);
    }
    if(duel_original(i)){r->start=0;return;}
#endif
#ifndef BF_SPATIAL_LIVE
    bot_log("spR %u %d %u %d %d %d %d %d %d %.4f",r->start,i,f-r->start,r->arrived,r->contact,lost,
        r->changed,after-r->first,invalid,damage);
#endif
    r->start=0;
}
static int sp_order(int i,const float *p){
    unsigned f=H->frame;
    BPTeam *s=bp_team+i;int side=s->team;
    SpMove *r=sp_move+i;
    /* Fixed, balanced trial cohort. The rest keep the installed baseline. */
    if(!v2_enabled || !bp_active || !g_nav || g_navBuilding ||
#if !defined(BF_DUEL) && !defined(BF_SPATIAL_LIVE)
       (i/2)%3 ||
#endif
       side<1 || side>2 ||
       !bp_can_rotate(i) || is_pilot_bot(i) || g_inject[i].n || g_gliding[i] ||
       g_hold[i] || g_prone[i] || DRIVE(i)->mode!=3 || DRIVE(i)->nact)return 0;
    if(!r->start){
        int pending=0;
#ifdef BP_JOBS
        pending=bpn_ready() && InterlockedCompareExchange(&bpn_tactics[i].task.state,0,0);
#endif
        if(!pending && (f<sp_after[i] || (f/15+i)%3))return 0;
        sp_after[i]=f+60;
        int a=-1,b=-1,ally=-1,report=-1;
        float da=1e6f,db=1e6f,gap=1e6f,danger=41;
        for(int j=0;j<32;j++)if(bp_flags[j].valid){
            float d=bp_metres(p,bp_flags[j].pos);
            if(d<da){b=a;db=da;a=j;da=d;}
            else if(d<db){b=j;db=d;}
        }
        if(b<0)return 0;
        for(int j=0;j<H->botCount;j++){
            BPTeam *t=bp_team+j;
            if(!t->mobile || t->team!=side)continue;
            float d=bp_metres(p,t->position);if(j!=i && d<gap){gap=d;ally=j;}
            if(!t->reported || f-t->reported>180)continue;
            float e=bp_metres(p,t->contact);if(e<danger){danger=e;report=j;}
        }
#if defined(BF_DUEL) || defined(BF_SPATIAL_LIVE)
        /* Distances are clipped at 48 and 70 m. Preserve the original long
           route outside the model's local context instead of resetting the
           path at every short waypoint. Use the same scope for both sides. */
        if(report<0 && db>=70.f && (da>=48.f || flag_ours(a,side)))return 0;
#endif
#ifdef BF_DUEL
        if(duel_original(i)){
            *r=(SpMove){.start=f,.body=s->body,.flag={bp_flags[a].identity,bp_flags[b].identity},
                .side=side,.idx={a,b},.first=sp_control(a,side)+sp_control(b,side),
                .hp=soldier_health(s->body),.origin=p[1],.da=da,.db=db};
            memcpy(r->pos,p,12);
            return 0;
        }
#endif
        if(ally<0)return 0;
        int root=nav_nearest_node(g_nav,p[0],p[1],p[2]);
        if(root<0)return 0;
        int nodes[12];float cost[12],q[12][3],x[12][16],prob[12],tmp[2],scratch[2][3];
        unsigned seed=bf_mix(7151u*i+7309u*f);
        int async=0;
#ifdef BP_JOBS
        if(bpn_ready()){
            async=bpn_scene(i,a,b,root,p,seed,nodes,prob);
            if(async<0)return 0;
        }
#endif
        if(!async && v2_search(g_nav,root,0,0,tmp,scratch,nodes,cost,seed)<12)return 0;
        nav_node_pos(g_nav,root,q[0]);
        if(bp_metres(p,q[0])>3 || fabsf(p[1]-q[0][1])>1.5f)return 0;
        float hp=soldier_health(s->body),top=-1e9f,total=0;
        int own=sp_control(a,side),second=sp_control(b,side);
        for(int j=0;j<12;j++){
            nav_node_pos(g_nav,nodes[j],q[j]);
            float *z=x[j];
            if(async){
                z[0]=fminf(1,fmaxf(-1,(da-bp_metres(q[j],bp_flags[a].pos))/20));
                cost[j]=bp_metres(p,q[j]);
            }else{
                float d=bp_metres(q[j],bp_flags[a].pos),e=bp_metres(q[j],bp_flags[b].pos);
                z[0]=(da-d)/20;z[1]=(db-e)/20;z[2]=d/48;z[3]=e/70;
                z[4]=(q[j][1]-p[1])/7;z[5]=cost[j]/22;z[6]=__builtin_popcount(g_nav->edges[nodes[j]])/8.f;
                z[7]=bp_metres(q[j],bp_team[ally].position)/28;
                z[8]=report>=0?(danger-bp_metres(q[j],bp_team[report].contact))/20:0;
                z[9]=hp/100;z[10]=own;z[11]=second;z[12]=bp_flags[a].close[side]/3.f;
                z[13]=report>=0;z[14]=report>=0?danger/40:0;z[15]=gap/28;
                for(int k=0;k<16;k++)z[k]=fmaxf(-1,fminf(1,z[k]));
                prob[j]=sp_eval(z);
            }
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
            if(report>=0 && danger<65 && fabsf(q[j][1]-p[1])<2.5f && cost[j]>2){
                BPEView v={.hp=hp,.range=danger,.pressure=1-.55f*danger/65,.motion=.65f,
                    .progress=.5f+.5f*z[0],.gap=.25f};
                float u[10];
                bpe_route(p,q[j],bp_team[report].contact,v,1,1,u);
                prob[j]+=1.6f*(fmaxf(u[2],u[3])-u[0]-.45f);
            }
#endif
#ifdef BF_SPATIAL_LIVE
            /* Preserve the learned local options, but don't keep circling
               our own congested flag when the squad is breaking out. */
            float urge=bp_siege_push(i);
            if(urge>0){
                int k=bp_strategy_goal(side,s->squad);
                if(k>=0){
                    float *dest=bp_flags[k].pos;
                    float delta=bp_metres(p,dest)-bp_metres(q[j],dest);
                    prob[j]+=urge*fminf(1.6f,fmaxf(-1.6f,delta*.16f));
                }
            }
#endif
            top=fmaxf(top,prob[j]);
        }
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
        /* The squad order supplies direction. The soldier samples a route
           family, then uses the frozen spatial policy inside that family. */
        BPChoice formation={0};
        int sq=player_squad(H->bots[i]),peer=-1;
        float range=49;
        for(int j=0;sq>0 && j<H->botCount;j++){
            BPTeam *t=bp_team+j;
            if(j==i || !t->mobile || t->team!=side || player_squad(H->bots[j])!=sq ||
               DRIVE(j)->mode!=3)continue;
            float distance=bp_metres(t->position,p);
            if(distance<=49 && bpf_reunion(i,j)){range=distance;peer=j;break;}
            if(distance<=range){range=distance;peer=j;}
        }
        if(peer>=0){
            BotDrive *other=DRIVE(peer);
            float *mate=bp_team[peer].position;
            float vx=other->tx-mate[0],vz=other->tz-mate[2];
            float ahead=fminf(1,(range>15?5.f:10.f)/fmaxf(1,hypotf(vx,vz)));
            float ux=mate[0]+ahead*vx-p[0],uz=mate[2]+ahead*vz-p[2],len=hypotf(ux,uz);
            if(len>3){
                int arm[12],mask=0;float score[2]={-1e6f,-1e6f};
                int rejoin=bpf_reunion(i,peer);
                for(int j=0;j<12;j++){
                    float x=q[j][0]-p[0],z=q[j][2]-p[2],d=hypotf(x,z);
                    float sep=bp_metres(q[j],bp_team[peer].position);
                    arm[j]=(ux*x+uz*z>.70f*d*len && (range<=15 || sep<range-1) &&
                        fabsf(q[j][1]-bp_team[peer].position[1])<fmaxf(3,fabsf(p[1]-bp_team[peer].position[1])+.2f));
                    if(arm[j] && range>10)prob[j]+=1.4f*bf_unit((range-sep)/12);
                    if(arm[j] && rejoin){
                        float meet=hypotf(x-ux,z-uz);
                        prob[j]+=1.9f*bf_unit((len-meet)/12)-.9f*bf_unit((3-meet)/3);
                    }
                    if(d<3)continue;
                    mask|=1<<arm[j];score[arm[j]]=fmaxf(score[arm[j]],prob[j]);
                }
                if(mask==3){
                    formation=bpf_context(i,peer,p,hp,bp_flags[a].pos[1]-p[1],(score[0]-score[1])/4,0);
                    int join=bpf_pick(&bpf_model,&formation,mask,(bf_mix(seed^0x8591u)>>8)/16777216.f);
                    top=score[join];
                    for(int j=0;j<12;j++)if(arm[j]!=join || hypotf(q[j][0]-p[0],q[j][2]-p[2])<3)
                        prob[j]=-INFINITY;
                }
            }
        }
#endif
        for(int j=0;j<12;j++)total+=(prob[j]=expf(prob[j]-top));
        if(!(total>0) || !isfinite(total))return 0;
        float dice=(bf_mix(seed^0x793f9a3u)>>8)/16777216.f*total;
        int pick=0;while(pick<11 && dice>=prob[pick])dice-=prob[pick++];
        *r=(SpMove){.start=f,.body=s->body,.flag={bp_flags[a].identity,bp_flags[b].identity},
            .side=side,.idx={a,b},.first=own+second,.hp=hp,.origin=p[1]};
        memcpy(r->goal,q[pick],12);
#ifdef BP_JOBS
        if(async && fabsf(r->goal[1]-p[1])>=2.6f)bpn_y++;
#endif
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
        r->formation=formation;r->distance=bp_metres(p,r->goal);
        if(formation.valid && peer>=0){
            r->pair=peer;r->squad=sq;r->mate=bp_team[peer].body;r->separation=range;
            r->mateHealth=soldier_health(r->mate);
            r->atMove=-1;r->wasSplit=bpf_reunion(i,peer);
            bpf_record(i,peer,formation);
        }
#endif
#ifdef BF_DUEL
        r->da=da;r->db=db;memcpy(r->pos,p,12);
#endif
#ifndef BF_SPATIAL_LIVE
        bot_log("spD %u %d %d %d %.8f %.3f %.3f",f,i,side,pick,prob[pick]/total,
                bp_metres(p,r->goal),r->goal[1]-p[1]);
        for(int j=0;j<12;j++){
            float *z=x[j];
            bot_log("spX %u %d %d %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",
                f,i,j,z[0],z[1],z[2],z[3],z[4],z[5],z[6],z[7],z[8],z[9],z[10],z[11],z[12],z[13],z[14],z[15]);
        }
#endif
        g_pathN[i]=g_pathAt[i]=0;
    }
    if(r->body!=s->body || r->side!=side || f-r->start>=285)return 0;
#if defined(BF_SPATIAL_LIVE) && defined(BP_ROUTE_FIELD)
    /* After reaching a meeting point, allow one short continuation along
       the same mate's route. End on contact, reassignment or loss of progress. */
    if(r->wasSplit && r->formation.valid && r->formation.join && !r->contact &&
       (r->arrived || f-r->start>=162) && f-r->start<264 &&
       (unsigned)r->pair<H->botCount && bp_team[r->pair].body==r->mate &&
       bp_team[r->pair].team==side && bp_team[r->pair].squad==r->squad &&
       s->squad==r->squad && bp_team[r->pair].mobile && !bp_recall[i] &&
       !bp_recall[r->pair] && !DRIVE(i)->enemy && !DRIVE(i)->manual){
        BPTeam *peer=bp_team+r->pair;
        float sep=bp_metres(p,peer->position);
        if(sep>9 && sep<38 && sep<r->separation+4 && DRIVE(r->pair)->mode==3 &&
           (r->arrived || (r->atMove>=0 && r->atMove<r->separation-1))){
            BotDrive *d=DRIVE(i);
            d->tx=peer->position[0];d->tz=peer->position[2];
            g_driveTy[i]=peer->position[1];g_stopNear[i]=5;
            return 1;
        }
    }
#endif
#if defined(BF_DUEL) || defined(BF_SPATIAL_LIVE)
    if(r->arrived || f-r->start>=162)return 0;
#endif
    BotDrive *d=DRIVE(i);d->tx=r->goal[0];d->tz=r->goal[2];g_driveTy[i]=r->goal[1];g_stopNear[i]=1.35f;
    return 1;
}
