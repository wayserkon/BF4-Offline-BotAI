/* Only identified direct-fire emplacements. A mortar must not inherit
   machine-gun ballistics. Unarmed passenger seats remain passengers. */
enum { BP_MOUNT_MG=1,BP_MOUNT_AT };
typedef struct {char *gun,*body;unsigned since,last,next;int kind;} BPStation;
static BPStation bp_station[MAX_BOTS];
static int bp_mount_kind(const char *s){
    if(strstr(s,"KORNET") || strstr(s,"TOW") || strstr(s,"HJ8"))return BP_MOUNT_AT;
    if(strstr(s,"50CAL") || strstr(s,"KORD") || strstr(s,"M2HB") ||
       !strcmp(s,"M2") || strstr(s,"M2_"))return BP_MOUNT_MG;
    return 0;
}
static int bp_mount_accept(int kind,int vehicle,int heavy,int jet,float d){
    if(kind==BP_MOUNT_AT)return vehicle && !jet && d>=22 && d<=225;
    return !heavy && !jet && d>=3 && d<=(vehicle?250:150);
}
static int bp_operating(int i,char *v){
    return v && bp_station[i].gun==v && bp_station[i].body==player_soldier(H->bots[i]);
}
static char *gunner_target(int,const float *,float *);
static void bp_station_tick(void){
    unsigned f=H->frame;
    for(int i=0;i<H->botCount;i++){
        char *pl=H->bots[i],*so=player_soldier(pl),*v=player_vehicle(pl);
        BotDrive *d=DRIVE(i);BPStation *s=bp_station+i;
        if(s->gun){
            if(!so || s->body!=so || s->gun!=v || !vehicle_valid(v)){
                *s=(BPStation){.next=f+600};continue;
            }
            if(g_gnTarget[i] && g_gnGun[i])s->last=f;
            if(f-s->last>180 || f-s->since>1200 || (g_hitAt[i] && f-g_hitAt[i]<30)){
                if(!g_exitUntil[i]){bot_exit_vehicle(i);bot_log("emplacement: leave b=%d",i);}
            }
            continue;
        }
        if((f+7*i)%90 || !so || v || f<s->next || d->manual || d->enemy || d->nact ||
           is_pilot_bot(i) || g_reviving[i] || g_giveOn[i] || g_placeAt[i] || g_gliding[i] ||
           g_inCover[i] || g_boardUntil[i] || g_rocketVeh[i] || g_inject[i].n ||
           (g_hitAt[i] && f-g_hitAt[i]<150))continue;
        float p[3];
        if(!safe_read(so+OFF_SOLDIER_POS,p,12) || !sane_pos(p))continue;
        int team=player_team(pl);
        for(int k=0;k<g_vregN;k++){
            char *gun=g_vreg[k],name[48];float q[3],target[3];
            if(!vehicle_valid(gun) || !vehicle_pos(gun,q) || bp_metres(p,q)>4.8f ||
               fabsf(p[1]-q[1])>1.6f || vehicle_kind(gun)!=VK_STATIC ||
               vehicle_occupied(gun) || !vehicle_board_safe(gun) ||
               (vehicle_team(gun) && vehicle_team(gun)!=team))continue;
            vehicle_name(gun,name,sizeof name);
            s->kind=bp_mount_kind(name);
            if(!s->kind)continue;
            q[1]+=1.35f;
            float eye[]={p[0],p[1]+1.35f,p[2]};
            if(ray_hit(eye,q,NULL,NULL) || !gunner_target(i,q,target)){s->kind=0;continue;}
            if(bot_board(i,gun)){
                s->gun=gun;s->body=so;s->since=s->last=f;
                bot_log("emplacement: mount b=%d kind=%d",i,s->kind);
            }else{s->kind=0;s->next=f+360;}
            break;
        }
    }
}
