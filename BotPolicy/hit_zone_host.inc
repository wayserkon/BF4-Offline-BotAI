/* No hit bone or reliable grounded flag in this host. Use the pose-relative
   eye line, only with a clear lane. All normal motor and recoil errors remain. */
static int bpz_clear(const float *eye,const float *p,float h){
    float q[]={p[0],p[1]+h,p[2]};
    return bf_line_open(eye,q) && !bf_smoked(eye,q);
}
static float bpz_height(int i,const BPView *v,const float *eye,const float *p,
                        char *foe,int torso,int pose){
    BPState *s=bp_bots+i;
    BPHandling *h=bp_hand+i;
    float high=bf_eye_height(foe),low=bf_target_height(foe);
    if(!s->zoneSet || s->stance!=pose ||
       (s->started && s->zonePhase!=s->phase && v->now-s->phase>=s->on+s->rest)){
        BPEView o=bp_open[i].view;
        float jitter=bp_unit(fabsf(h->flick)+fabsf(h->lag)*v->distance+h->aim_chance*.006f+
                             h->kick_chance*.003f);
        float x[]={v->distance/85,h->cross,h->swing,h->move,jitter,o.target,
            s->zoneSet && s->stance!=pose?1:.12f+.58f*h->cross,o.pressure,0,.5f,0,0};
        float u[6];bpz_scores(x,u);
        s->head=bpz_pick(u,torso,1,(bp_draw(v,s->first+s->phase+9043u)>>8)/16777216.f);
        s->zoneSet=1;s->zonePhase=s->phase;s->stance=pose;
    }
    s->aimHigh=!torso || (s->head && bpz_clear(eye,p,high));
    return s->aimHigh?high:low;
}
