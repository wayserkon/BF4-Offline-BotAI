/* Use the host's no-character query across the complete segment, including
   the first half metre and the space immediately ahead of the target. */
static int bf_line_open(const float *a,const float *b){
    if(!sane_pos(a)||!sane_pos(b)||!rd64(EXE(RVA_RAYCASTER)))return 0;
    int mask=g_rayMask,flags=g_rayFlags;
    g_rayMask=0xffff;g_rayFlags=0x34;
    int hit=ray_hit(a,b,NULL,NULL);
    g_rayMask=mask;g_rayFlags=flags;
    return !hit;
}
static float bf_eye_height(char *so){
    unsigned pose=rd32(so+OFF_SOLDIER_POSE);
    return pose==2?.45f:pose==1?1.10f:1.60f;
}
static float bf_target_height(char *so){
    unsigned pose=rd32(so+OFF_SOLDIER_POSE);
    return pose==2?.35f:pose==1?.85f:1.20f;
}
static unsigned bf_rejected,bf_clear_shots;
static int bf_barrel(const float *eye,float yaw,float pitch,float dist){
    if(!isfinite(yaw+pitch+dist)||fabsf(pitch)>1.55f||dist<.05f)return 0;
    float a[]={eye[0],eye[1]-.13f,eye[2]};
    float b[]={a[0]+dist*sinf(yaw),a[1]+dist*tanf(pitch*PITCH_UP),a[2]+dist*cosf(yaw)};
    int open=bf_line_open(a,b);
    if(open)bf_clear_shots++;else bf_rejected++;
    return open;
}
