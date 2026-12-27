static char *g_repVeh[MAX_BOTS];
/* The sector picker can clear g_hold while replacing a route without
   entering its "leave point" branch. Drop only that automatic point aim
   before aim_tick can override this frame's steering. */
static void bp_release_guard(int i,BotDrive *d){
    if(g_aimPtOn[i]==1 && !g_hold[i] && d->mode==3 && !d->manual &&
       !d->enemy && !d->nact && !g_reviving[i] && !g_rocketVeh[i] &&
       !g_giveOn[i] && !g_placeAt[i] && !g_nadeAt[i] && !g_repVeh[i] &&
       !g_boardUntil[i] && !g_inject[i].n && !d->aimAt[0])
        g_aimPtOn[i]=d->aimOn=0;
}
/* Keep world-space motion on the current leg while the view turns.
   Real fights, short corners and traversal keep their existing motors. */
static void bp_scan_run(int i,BotDrive *d,BPReact *b){
    BPScanMove *m=bp_scan_move+i;
    unsigned f=H->frame;
    if(m->frame!=f || !m->body || m->body!=b->body || b->stage || d->mode!=3 ||
       d->manual || d->enemy || d->aimOn || d->nact || d->fwd<.95f ||
       fabsf(d->strafe)>.02f || g_hold[i] || g_aimPtOn[i] || g_inCover[i] ||
       g_nadeAt[i] || g_placeAt[i] || g_giveOn[i] || g_reviving[i] || g_gliding[i] ||
       g_boardUntil[i] || g_rocketVeh[i] || g_repVeh[i] || g_passive[i] || g_inject[i].n ||
       f<d->sideUntil || f<d->vaultUntil || f<d->jumpUntil || f<d->backUntil)return;
    if(m->seam){
        d->fwd=cosf(m->error);d->strafe=bp_strafe_input(sinf(m->error));
        if(d->fwd<.92f)d->sprint=0;
        return;
    }
    if(!d->sprint || m->range2<36 || fabsf(m->error)>.32f || fabsf(d->turn)>.15f ||
       f<d->reloadUntil || bp_since_hit(i)<100 || (b->dangerAt && f-b->dangerAt<110))return;
    unsigned period=106+(i*17u)%47,clock=f+i*71u,phase=clock%period;
    if(phase>44)return;
    float offset=((clock/period+i)&1?.24f:-.24f)*sinf(phase*(3.14159265f/44));
    float angle=m->goal+offset,clear;
    if(!bp_open_bearing(i,m->body,angle,2,&clear))return;
    float delta=bp_angle(angle-m->yaw);
    if(fabsf(delta)>.4f)return;
    d->turn=TURN_SIGN*delta*.87f;
    d->fwd=cosf(m->error);d->strafe=bp_strafe_input(sinf(m->error));
}
