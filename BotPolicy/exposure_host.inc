#include "exposure.h"
static int bf_line_open(const float *,const float *);
static int bf_floor_link(const float *,const float *);

/* Use the observed injury and recent discharge cues. Never acquire an
   invisible target from audio or copy its precise coordinates into memory. */
static int bpe_locate(int i,const float *me,BPReact *b,char **seen){
    unsigned f=H->frame;
    int team=player_team(H->bots[i]);
    char *direct=g_dmgSo[i]==b->body && f-g_dmgAt[i]<12?g_dmgBy[i]:NULL;
    float score=0,yaw=0,range=0;
    *seen=NULL;
    int kind=0;
    if(!safe_read(b->body+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return 0;
    float eye[]={me[0],me[1]+1.48f,me[2]};
    for(int j=0;j<bp_walk_count;j++){
        BPWalker *w=bp_walk+j;
        if(w->team!=3-team || !isfinite(w->yaw))continue;
        int k=bot_index(w->who);
        unsigned fired=k>=0 && bp_react[k].body==w->body?bp_react[k].fired:0;
        int shot=fired && f-fired<23,confirm=w->who==direct;
        int contact=w->who==DRIVE(i)->enemy;
        if(!confirm && !shot && !contact)continue;
        float r=bp_metres(me,w->pos);
        if(!(r>.5f && r<(confirm || contact?160:78)))continue;
        float a=atan2f(w->pos[0]-me[0],w->pos[2]-me[2]);
        float alignment=-cosf(w->yaw-a);
        if(!confirm && !contact && alignment<.83f)continue;
        float q=confirm?10:shot?2+2*alignment-r/70.f-(f-fired)*.04f:1;
        if(q<=score)continue;
        float t[]={w->pos[0],w->pos[1]+1.25f,w->pos[2]};
        int clear=bf_line_open(eye,t);
        if(!clear && !confirm && (!shot || r>29))continue;
        if(!clear)q*=.4f;
        int visible=(contact || cosf(a-yaw)>.5f) && clear && !bf_smoked(eye,t);
        if(!visible && !(confirm || shot))continue;
        if(q<=score)continue;
        score=q;kind=confirm?3:shot?2:1;
        *seen=visible?w->who:NULL;
        if(visible)memcpy(b->source,w->pos,12);
        else{
            float step=confirm?.18f:.39f;
            a=roundf(a/step)*step;
            range=r<14?10:r<32?23:44;
            b->source[0]=me[0]+range*sinf(a);
            b->source[1]=me[1]+4*roundf((w->pos[1]-me[1])*.25f);
            b->source[2]=me[2]+range*cosf(a);
        }
    }
    if(!kind && b->heard && f-b->heard<100){
        memcpy(b->source,b->sound,12);kind=4;
    }
    if(!kind && b->dangerAt && f-b->dangerAt<78){
        memcpy(b->source,b->lastDanger,12);return 5;
    }
    if(kind){
        memcpy(b->lastDanger,b->source,12);b->dangerAt=f;
    }
    return kind;
}
/* Count blocked lines across the firing sector. Smoke only obscures
   observation. For an uncertain source sample local protection, avoiding
   obstructions at the guessed shooter's location. */
static float bpe_shield(const float *p,const float *src,int uncertain,int rays){
    float dx=src[0]-p[0],dz=src[2]-p[2],r=hypotf(dx,dz);
    if(!(r>1))return 0;
    float sum=0,t=uncertain?fminf(1,9/r):1;
    for(int k=0;k<rays;k++){
        float side=(k==0?0:k==1?1:-1)*(uncertain?1.55f:.85f)/r;
        float a[]={p[0],p[1]+(k?1.52f:1.04f),p[2]};
        float z[]={p[0]+t*dx+side*dz,p[1]+1.5f+t*(src[1]-p[1]),p[2]+t*dz-side*dx};
        sum+=!bf_line_open(a,z)?1:bf_smoked(a,z)?.38f:0;
    }
    return sum/rays;
}
static float bpe_route(const float *me,const float *q,const float *src,BPEView v,int uncertain,int rays,float *u){
    float mid[3];
    for(int k=0;k<3;k++)mid[k]=(me[k]+q[k])*.5f;
    v.length=bp_metres(me,q);
    v.end=bpe_shield(q,src,uncertain,rays);
    v.mid=bpe_shield(mid,src,uncertain,1);
    bpe_values(v,u);
    return v.end;
}
static float bpe_roll(int i,unsigned f){
    return (bf_mix(823u*i+f*1597u)>>8)/16777216.f;
}
