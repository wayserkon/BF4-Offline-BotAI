#include "role_weights.h"
/* Longer assignments for volunteers. Team reports and public flags only.
   Roles 0..9 match Learning/roles.py. No direct firing or aiming commands. */
typedef struct {
    char *body,*flag,*dest;
    int side,k,to,role,phase,contact,reached,stopped,initial;
    unsigned at,arrived;
    float way[2][3];
} V2Post;
static V2Post v2_posts[MAX_BOTS];
static unsigned v2_retry[MAX_BOTS];
static void v2_watch(int i,unsigned f){
    V2Post *r=v2_posts+i;
    if(!r->at)return;
    BPTeam *s=bp_team+i;
    BPFlag *a=bp_flags+r->k,*b=bp_flags+r->to;
    int gone=s->body!=r->body || s->team!=r->side || !s->mobile;
    int invalid=!a->valid || a->identity!=r->flag || !b->valid || b->identity!=r->dest;
    if(!gone){
        if(DRIVE(i)->enemy)r->contact=1;
        float *goal=r->way[1];
        if(!r->reached && bp_metres(s->position,goal)<5 && fabsf(s->position[1]-goal[1])<2.4f){
            r->reached=1;r->arrived=f;
        }
    }
    if(gone || invalid || f-r->at>=(r->role==9?1800:720)){
        bot_log("v2P %u %d %d %d %d %d %d %d %d %d",r->at,i,r->role,r->reached,r->contact,gone,
            invalid,r->initial,b->state[r->side]==BP_OWN,r->stopped);
        v2_retry[i]=f+540;r->at=0;return;
    }
    if((r->reached && !r->contact && f-r->arrived>150) ||
       (r->role!=0 && r->role!=5 && (a->state[r->side]==BP_LOSING || a->close[r->side]<2)) ||
       bp_reinforce[i] || bp_rotate[i].phase || (r->role==9 && b->state[r->side]==BP_OWN))r->stopped=1;
}
static int v2_post(int i,const float *p){
    V2Post *r=v2_posts+i;
    BPTeam *s=bp_team+i;int side=s->team;
    unsigned f=H->frame;
    if(side<1 || side>2 || !v2_free(i) || is_pilot_bot(i))return 0;
    if(!r->at){
        if(f<v2_retry[i] || (i+f/15)%3 || soldier_health(s->body)<58)return 0;
        v2_retry[i]=f+90;
        int k=-1;float nearD=36;
        for(int j=0;j<32;j++){
            BPFlag *a=bp_flags+j;
            if(!a->valid || fabsf(a->pos[1]-p[1])>6)continue;
            float d=bp_metres(a->pos,p);
            if(d<nearD && d>5){nearD=d;k=j;}
        }
        if(k<0)return 0;
        BPFlag *a=bp_flags+k;
        int slots[10]={0},posted=0,assigned=0,raids=0;
        for(int j=0;j<H->botCount;j++){
            V2Post *q=v2_posts+j;
            if(!q->at || q->stopped || q->side!=side)continue;
            raids+=q->role==9;
            if(q->k!=k)continue;
            slots[q->role]++;assigned++;
            posted+=q->role==2 || q->role>=6;
        }
        int inside=a->close[side]-(nearD<13);
        int quiet=a->state[side]==BP_OWN && !a->contact[side];
        if(assigned>=(quiet?1:3) || inside<0 || (inside<2 && quiet))return 0;
        int back=-1,feed=-1;float farD=0,incoming=220;
        for(int j=0;j<32;j++){
            BPFlag *b=bp_flags+j;
            if(!b->valid || j==k || b->state[side]!=BP_HOSTILE)continue;
            float d=bp_metres(b->pos,a->pos);
            if(d<incoming && d>20){feed=j;incoming=d;}
            if(d>farD && d>48 && d<140 && b->friends[side]<2 && !b->contact[side]){
                farD=d;back=j;
            }
        }
        float *center=a->pos;
        float *toward=feed<0?NULL:bp_flags[feed].pos;
        float dx=toward?toward[0]-center[0]:center[0]-p[0];
        float dz=toward?toward[2]-center[2]:center[2]-p[2];
        float len=hypotf(dx,dz);if(len<1)return 0;
        dx/=len;dz/=len;
        int defend=a->state[side]==BP_LOSING,own=a->state[side]==BP_OWN;
        float x[14]={1,bf_unit(inside/6.f),bf_unit((a->friends[side]-(nearD<24))/9.f),
            a->contact[side],own,defend,a->state[side]==BP_TAKING,back>=0,nearD/36,posted/3.f,
            bf_unit(1-incoming/220),bf_unit((slots[1]+slots[3]+slots[4]+a->flanks[side])*.5f)};
        x[12]=x[1]*x[3];x[13]=x[1]*x[10];
        float goal[10][3],via[10][3],weights[10]={0},total=0;
        int mask=0;
        for(int j=0;j<10;j++){
            if(slots[j] || (own && !a->contact[side] && j==0))continue;
            if(quiet && j!=7 && j!=8 && j!=9)continue;
            if(quiet && incoming>115 && j!=9)continue;
            if(j!=0 && j!=5 && (defend || inside<2 || assigned+a->flanks[side]>=inside-1))continue;
            if((j==7 || j==8) && feed<0)continue;
            if(j==9 && (back<0 || raids || inside<4 || !own || a->contact[side]))continue;
            if(j==5 && !defend && !a->contact[side])continue;
            if(j==6 && !a->contact[side])continue;
            int ok=0;
            if(j==2){
                if(k<16)for(int l=0;l<g_perchN[k];l++){
                    float *q=g_perch[k][l];
                    if(q[1]-center[1]<2.6f || bp_metres(q,center)>32 || !bp_perch_ok(i,l,k,p))continue;
                    if(bp_side_node(p,q,goal[j])){ok=1;break;}
                }
            }else if(j==9)ok=bp_side_node(p,bp_flags[back].pos,goal[j]);
            else for(int pass=0;pass<2 && !ok;pass++){
                static const float fwd[]={0,3,0,17,6,-5,-14,26,17,0};
                static const float lateral[]={3,17,0,7,23,6,10,6,12,0};
                float sign=((i/2+pass+f/720)&1)?1:-1;
                float w=sign*lateral[j];
                float q[]={center[0]+dx*fwd[j]+dz*w,center[1],center[2]+dz*fwd[j]-dx*w};
                if(!bp_side_node(p,q,goal[j]))continue;
                if(j==3 || j==4 || j==7 || j==8){
                    float bend[]={center[0]-dx*4+dz*sign*18,center[1],center[2]-dz*4-dx*sign*18};
                    if(!bp_side_node(p,bend,via[j]))continue;
                }
                ok=1;
            }
            if(!ok)continue;
            float value=0;for(int h=0;h<14;h++)value+=x[h]*v2_role_weights[h*10+j];
            weights[j]=expf(value);total+=weights[j];mask|=1<<j;
        }
        if(!(total>0) || !isfinite(total) || mask==1)return 0;
        float u=(bf_mix(f*1301u+i*1753u+741u)>>8)/16777216.f*total;
        int role=-1;
        for(int j=0;j<10;j++)if(weights[j]>0){role=j;u-=weights[j];if(u<0)break;}
        if(role<0)return 0;
        int to=role==9?back:k;
        *r=(V2Post){.body=s->body,.flag=a->identity,.side=side,.k=k,.to=to,.dest=bp_flags[to].identity,
            .at=f,.role=role,.initial=bp_flags[to].state[side]==BP_OWN,
            .phase=!(role==3 || role==4 || role==7 || role==8)};
        if(!r->phase)memcpy(r->way[0],via[role],12);
        memcpy(r->way[1],goal[role],12);
        bot_log("v2Q %u %d %d %d %d %d %d %.7f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f",
            f,i,side,k,to,role,mask,weights[role]/total,x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8],x[9],x[10],x[11],x[12],x[13]);
        g_pathN[i]=g_pathAt[i]=0;
    }
    if(r->stopped || r->body!=s->body || r->side!=side)return 0;
    if(r->reached && (r->role==0 || r->role==9 || bp_metres(p,r->way[1])>7))return 0;
    if(!r->phase && bp_metres(p,r->way[0])<4 && fabsf(p[1]-r->way[0][1])<2.4f){
        r->phase=1;g_pathN[i]=g_pathAt[i]=0;
    }
    float *q=r->way[r->phase];
    DRIVE(i)->tx=q[0];DRIVE(i)->tz=q[2];g_driveTy[i]=q[1];g_stopNear[i]=2.f;
    return 1;
}
