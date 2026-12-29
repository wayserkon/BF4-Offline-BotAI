"""Integration points for the pinned upstream source, after v1.4 edits."""

def integrate(lines,before):
    # Keep zoom outside the inventory pulse and the fire/stance action list.
    before(300,"#ifndef BP_NO_ZOOM\nstatic void bp_zoom_input(int,void *);\n#endif")
    before(319,"#ifndef BP_NO_ZOOM\n    bp_zoom_input(i,st);\n#endif")
    before(1079,"#ifndef BP_NO_ZOOM\nstatic void bp_zoom_commit(int,const int *,int);\n#endif")
    before(1102,"#ifndef BP_NO_ZOOM\n        bp_zoom_commit(i,acts,nact);\n#endif")
    before(5769,"""#if defined(BF_FIELD) && !defined(BP_NO_ZOOM)
        bp_zoom_plan(i,so,&current,held,mag,burst_style);
#endif""")
    # Player-issued Get Out remains authoritative. Never turn an automated
    # passenger drop into a free tank for the other side.
    before(2446,"""static int bp_crew_driver(int);
static int bp_essential(int,char *);
static void bp_adopt(int,char *);
static unsigned bp_manual_exit[MAX_BOTS];""")
    lines[2506-1]=lines[2506-1].replace("bot_exit_vehicle(i);","bp_manual_exit[i]=H->frame+900;bot_exit_vehicle(i);")
    before(2539,"""        bp_adopt(i,veh);
        if(bp_crew_driver(i) || bp_essential(i,veh)){g_strandedSince[i]=0;continue;}
        for(int b=0;b<H->botCount && !human;b++)if(b!=i && player_vehicle(H->bots[b])==veh && bp_crew_driver(b))human=1;""")
    before(2998,"""typedef struct BPHulk BPHulk;
static BPHulk *bp_scrapping[MAX_BOTS];
static int bp_scrap(int,char *,int);
static char *bp_recycle(int,int,const float *);""")
    before(3001,"    bp_scrapping[i]=NULL;")
    lines[3017-1]=lines[3017-1].replace("!vehicle_enemy_driver(veh, player_team(pl))",
        "!(bp_scrapping[i]?bp_scrap(i,veh,0):vehicle_enemy_driver(veh, player_team(pl))!=NULL)")
    lines[3048-1]=lines[3048-1].replace("d->nact = 1;",'if(bp_scrapping[i] && !bp_scrap(i,veh,1)){end_rocket(i,"recycle cancelled");continue;}\n                d->nact = 1;')
    before(3074,"        if(!best)best=bp_recycle(i,team,me);")
    before(3078,'        if(bp_scrapping[i]){bot_log("fleet: recovery target b=%d",i);continue;}')
    before(3207,"static int bp_key_vehicle(char *);")
    before(3542,"static char *bp_stalled[MAX_BOTS];\nstatic int bp_jammed(int,char *,const float *);")
    lines[3549-1]=lines[3549-1].replace("d->fwd = 0;", "bp_stalled[i]=NULL;g_progAt[i]=0;d->fwd = 0;")
    lines[3599-1]=lines[3599-1].replace("memcpy(g_progPos", "bp_stalled[i]=NULL;memcpy(g_progPos")
    before(3601,"            if(bp_key_vehicle(veh) && bp_jammed(i,veh,vp))return 0;")
    before(3996,'static int bp_landing(const float *,float,float);\n#include "crew.inc"\n#include "fleet.inc"\n#include "stranded.inc"')
    before(3999,"    bp_dispatch();bp_crew_tick();")
    before(4007,"            if(H->frame<bp_manual_exit[i] || H->frame<bp_crew_next[i])continue;")
    before(4014,"        if(g_exitUntil[i])continue;")
    lines[4018-1]="""                if(!bp_key_vehicle(veh))for(int b=0;b<H->botCount;b++)
                    if(b!=i && player_vehicle(H->bots[b])==veh)bot_exit_vehicle(b);
"""
    before(4020,"""            if(hf>0 && hf<.30f && (H->frame+i)%30==0)
                bp_crew_safety(i,veh,hf,bp_stalled[i]==veh);""")
    before(4379,"""        if(noNode && H->frame-g_trapAt[i]<180)g_noNodeAt[i]=0;""")
    lines[4023-1]=lines[4023-1].replace("kind == VK_ATTACK_HELI","kind==VK_JET || kind == VK_ATTACK_HELI")
    before(4030,"            if(kind==VK_JET){bp_air_patrol(i,veh,ok?g:NULL);continue;}")
    before(4034,"""        char hull[48];vehicle_name(veh,hull,sizeof hull);
        int artillery=bp_artillery(hull);
        if(artillery)kind=VK_AA;""")
    lines[4034-1]=lines[4034-1].replace("kind == VK_TANK", "artillery || (kind==VK_BOAT && bp_key_vehicle(veh)) || kind == VK_AA || kind == VK_TANK")
    before(4061,"""        if(artillery){drive_vehicle(i,veh,fp[0],fp[2],95.f,f);continue;}
        if(kind==VK_BOAT && bp_ship(i,veh,vp,fp,f))continue;""")
    lines[4083-1]=lines[4083-1].replace("bot_exit_vehicle(b);","bp_auto_exit(b,veh);")
    before(4441,"                    if(bp_key_vehicle(v) || vehicle_bad(v))continue;")
    before(4817,'#include "fleet_squads.inc"')
    lines[4826-1]=lines[4826-1].replace("if(bp_player_squads(team,pl,n,human,&moves))continue;",
        """int filled=bp_player_squads(team,pl,n,human,&moves);
        if(bp_fleet_squads(team,human,&moves) || filled)continue;""")
    lines[4000-1]=lines[4000-1].replace("!is_pilot_bot(i)","(!bp_crew_driver(i) && !is_pilot_bot(i))")
    before(4016,"            bp_driver_risk(i,veh,hf);")
    before(4453,"""            if(r->state==1 && !r->leaveAt && H->frame-r->at>16*60)driverOk=0;
            if(r->state==2 && driverOk && player_vehicle(H->bots[r->driver])!=v)driverOk=0;""")
    lines[4454-1]=lines[4454-1].replace("bot_exit_vehicle(i)","bp_auto_exit(i,v)")
    lines[4482-1]=lines[4482-1].replace("r->state = 0;", "r->at=H->frame-4*60*60;")
    lines[4488-1]=lines[4488-1].replace("bot_exit_vehicle(i)","bp_auto_exit(i,v)")
    lines[4487-1]=lines[4487-1].replace("everyone out","passengers out")
    before(4465,"                    if(bp_crew_next[i]>H->frame && i!=r->driver)continue;")
    # Both engineer duties fit in the standard two gadget slots.
    lines[1279-1]="      else if(cls==1)gearRow=5; }\n"
    before(2533,"        if(bp_operating(i,veh)){g_strandedSince[i]=0;continue;}")
    before(2446,"static int bp_operating(int,char *);")
    before(3841,'#include "station.inc"')
    lines[3850-1]=""
    lines[3853-1]="        if(!bp_mount_accept(bp_station[i].kind,ev!=NULL,kd==VK_TANK || kd==VK_IFV || kd==VK_AA,kd==VK_JET,d))continue;\n"
    before(3863,"    bp_station_tick();")
    lines[3865-1]=lines[3865-1].replace("rd32(pl + 0x14e0) == 0","(rd32(pl + 0x14e0)==0 && !bp_operating(i,veh))")
    before(3866,"""        static unsigned seat[MAX_BOTS];
        unsigned current=(unsigned)rd32(pl+0x14e0);
        if(seat[i]!=current){seat[i]=current;g_gnVeh[i]=NULL;g_turFire[i]=0;g_gnTarget[i]=NULL;}""")
    lines[3904-1]=lines[3904-1].replace("g_turOn[i] = 0","g_turOn[i] = g_turFire[i] = 0")
    lines[3912-1]="""        int guided=bp_station[i].kind==BP_MOUNT_AT;
        if(fabsf(ey)<(guided?.025f:.052f) && fabsf(ep)<(guided?.025f:.052f) &&
           H->frame-g_gnShotAt[i]>(guided?250:40)){
            g_gnShotAt[i]=H->frame;g_turFire[i]=guided?6:20;
            if(bp_station[i].kind)bot_log("emplacement: fire b=%d kind=%d",i,bp_station[i].kind);
        }
"""
    before(3996,"static int bp_relief_target(int,int,const float *);")
    before(4050,"        if(kind==VK_TANK || kind==VK_IFV || kind==VK_AA)f=bp_relief_target(i,f,vp);")
    lines[4416-1]="""    int first=-1;
    for(int i=0;i<H->botCount;i++){
        char *p=H->bots[i];
        if(player_team(p)!=team || player_squad(p)!=sq || !player_soldier(p) ||
           player_vehicle(p) || DRIVE(i)->manual || DRIVE(i)->enemy || is_pilot_bot(i) ||
           g_reviving[i] || g_giveOn[i] || g_boardUntil[i] || g_gliding[i] || g_inCover[i])continue;
        if((BOT_CLASS(i)&3)==1)return i;
        if(first<0)first=i;
    }
    return first;
"""
    lines[4417-1]=""
    lines[4713-1]="#define REPAIR_RANGE 39.0f\n"
    before(4717,"""static unsigned bp_repair_retry[MAX_BOTS],bp_rep_progress[MAX_BOTS];
static float bp_rep_gap[MAX_BOTS],bp_rep_hp[MAX_BOTS];""")
    before(4720,"    bp_rep_progress[i]=H->frame;bp_rep_gap[i]=1e6f;bp_rep_hp[i]=0;")
    before(4727,"    bp_repair_retry[i]=H->frame+170;g_stopNear[i]=0;g_driveTy[i]=NAN;")
    before(4734,"    for(int i=0;i<H->botCount;i++)if(g_repVeh[i]==veh)return;")
    before(4738,"""        if(DRIVE(j)->enemy || g_reviving[j] || g_giveOn[j] || g_boardUntil[j] ||
           g_rocketVeh[j] || g_gliding[j] || H->frame<bp_repair_retry[j] || fabsf(p[1]-vp[1])>5)continue;""")
    lines[4751-1]=lines[4751-1].replace("if (g_repVeh[i]) g_repVeh[i] = NULL;", "if(g_repVeh[i]){g_repVeh[i]=NULL;d->manual=d->aimOn=d->nact=g_aimPtOn[i]=0;g_stopNear[i]=0;}")
    before(4753,'            if(!vehicle_valid(g_repVeh[i])){end_repair(i,"vehicle gone");continue;}')
    before(4759,"""            if(vehicle_speed(v)>4 || fabsf(vp[1]-me[1])>(dist<5?2.4f:5.f) ||
               (g_hitAt[i] && H->frame-g_hitAt[i]<60) || vehicle_enemy_driver(v,player_team(pl))){
                end_repair(i,"unsafe");continue;
            }
            if(dist+1<bp_rep_gap[i] || hf>bp_rep_hp[i]+.015f){
                bp_rep_progress[i]=H->frame;bp_rep_gap[i]=dist;bp_rep_hp[i]=hf;
            }
            if(H->frame-bp_rep_progress[i]>240){end_repair(i,"no progress");continue;}
            g_driveTy[i]=vp[1];""")
    before(4768,"        if(H->frame<bp_repair_retry[i] || g_boardUntil[i] || g_gliding[i] || g_rocketVeh[i] || g_inject[i].n)continue;")
    before(4776,"            if(fabsf(vp[1]-me[1])>4)continue;")
    before(2148,"static void bp_take_lift(int,int);")
    before(3654,"static int bp_strategy_goal(int,int);")
    before(3664,"    {int target=bp_strategy_goal(team,player_squad(pl));if(target>=0)f=target;}")
    before(4494,'#include "lift.inc"')
    lines[5449-1]=lines[5449-1].replace("bp_team_update();","bp_team_update();bp_strategy();bp_lift_tick();")
    before(4906,"    int strategic=bp_strategy_goal(team,squad);if(strategic>=0){if(defend)*defend=0;return strategic;}")
    lines[4435-1]=lines[4435-1].replace("150.0f","95.0f")
    lines[4436-1]="                float reach=fminf(95,trip*.34f),bd=reach*reach; char *best=NULL;\n"
    lines[4440-1]=lines[4440-1].replace("|| vt != team","|| (vt && vt != team)")
    lines[4465-1]=lines[4465-1].replace("dd > 200.0f","dd > (i==r->driver?110.f:42.f)")
    before(4466,"                    if(!g_sRider[i] && (DRIVE(i)->manual || g_reviving[i] || g_giveOn[i] || g_boardUntil[i] || g_gliding[i]))continue;")
    lines[4472-1]=lines[4472-1].replace("15 * 60","5 * 60")
    lines[3690-1]=lines[3690-1].replace("10 * 60","5 * 60")
    lines[3711-1]=lines[3711-1].replace("60.0f","34.0f")
    lines[4410-1]="#define SQUAD_DROP 30.f\n"
    # A partially lost home flag has its own response policy. Do not also
    # turn it into a full-squad offensive order until possession really changes.
    before(4859,"static int bp_guarded(int,int);")
    lines[4876-1]=lines[4876-1].replace("!flag_ours(f, team)", "!flag_ours(f, team) && !bp_guarded(f,team)")
    lines[4910-1]=lines[4910-1].replace("(unsigned)flag_ours(f, team)", "(unsigned)(flag_ours(f, team) || bp_guarded(f,team))")
    # Vehicle dismounts must not keep a 90-second assignment on a safe flag.
    before(5478,"        if(g_localFlag[i] && (g_localFlag[i]>g_flagN || flag_ours(g_localFlag[i]-1,team)))g_localFlag[i]=0;")
    before(5479,"""        if(raidTarget>=0){t=raidTarget;defend=0;}
            if(defend || (t>=0 && flag_ours(t,team))){
                if(bp_sweep(i,t,pos))continue;
                t=-1;
            }""")
    # Infantry uses a world-only query, so the probe can start inside the
    # shooter's capsule. Keep other game modes' vehicle checks unchanged.
    before(5678,"""#ifdef BF_FIELD
                eye[1]=me[1]+bf_eye_height(so);
                if(!bpz_clear(eye,ep,bf_target_height(es)) &&
                   !bpz_clear(eye,ep,bf_eye_height(es)))continue;
#else""")
    before(5679,"#endif")
    lines[857-1]=lines[857-1].replace("a < 0.6f","a < 0.74f")
    for k in [5486,5504]:
        lines[k-1]=lines[k-1].replace("(20 + rand() % 11)", "(bp_team[i].front ? 5 + rand()%5 : 12 + rand()%9)")
    # Reaching the inside of a corner early cuts into the next wall.
    lines[2004-1]="""        float range2=dx*dx+dz*dz;
        if(range2>1.69f || fabsf(w[1]-pos[1])>1.15f)break;
        if(range2>.32f && DRIVE(i)->mode==3 && !DRIVE(i)->manual){
            float vx=w[3]-w[0],vz=w[5]-w[2],dot=vx*dx+vz*dz;
            /* Do not cut an inside corner. Skip the node if already past it
               and the next few metres are clear at shoulder width. */
            if(dot<.78f*sqrtf(range2*(vx*vx+vz*vz))){
                float t=fminf(1,2.1f/fmaxf(.1f,hypotf(vx,vz)));
                float point[]={w[0]+t*vx,w[1]+t*(w[4]-w[1]),w[2]+t*vz};
                if(!nav_segment_clear(nav_ray,pos,point))break;
            }
        }
"""
    before(809,"static void bp_bend(int,BotDrive *,const float *,float,float,float);")
    before(866,"    if(!fine && !last)bp_bend(i,d,pos,wx,wz,yaw);")
    lines[869-1]=lines[869-1].replace("d->strafe = r;", "d->strafe = bp_strafe_input(r);")
    before(809,"static int bf_exiting(int);")
    before(809,"#if defined(BF_SPATIAL_LIVE) && defined(BF_SPATIAL) && defined(BF_ARENA)\nstatic void bpl_motion(int,char *,const float *,BotDrive *,float,float);\n#endif")
    before(809,"static void bpu_goal(int,char *,const float *,float *,float *,float *);\nstatic int bpu_skip(int,const float *);")
    before(826,"    bpu_goal(i,so,pos,&tx,&ty,&tz);")
    before(809,"static BPOrbit bp_orbits[MAX_BOTS];")
    before(848,"""    if(!fine && d->mode==3 && !d->manual && !d->enemy && !g_gliding[i] &&
        H->frame>=d->sideUntil && H->frame>=d->backUntil && H->frame>=d->vaultUntil &&
        dist>4 && !bf_exiting(i) &&
        bp_orbit(bp_orbits+i,so,H->frame,pos[0],pos[2],yaw)){
        float shortArc=remainderf(want-yaw,6.2831853f);
        if(bp_orbits[i].until==H->frame+42){
            /* Replan now, but keep following the last map waypoint while
               the worker runs instead of aiming through the whole wall. */
            g_pathAt[i]=0;bot_log("motion: replan b=%d",i);
        }
        if(dx*dx+dz*dz>.04f){
            d->fwd=cosf(shortArc);d->strafe=bp_strafe_input(sinf(shortArc));
            d->turn=fmaxf(-.55f,fminf(.55f,TURN_SIGN*shortArc*.57f));
            d->sprint=d->fwd>.94f && H->frame>=d->reloadUntil;
            return;
        }
    }""")
    # Face and move independently through an escape, including a real backstep
    # when the exit lies behind us. Otherwise the turn itself pushes into the wall.
    before(859,"""
    if(fine==1 && !bf_exiting(i)){
        float len=hypotf(dx,dz);
        if(len>.03f){
            float speed=len<.72f?.64f:1.f;
            d->fwd=speed*(dx*sinf(yaw)+dz*cosf(yaw))/len;
            float tangent=speed*(dx*cosf(yaw)-dz*sinf(yaw))/len;
            d->strafe=bp_strafe_input(tangent);
            d->turn=fmaxf(-1,fminf(1,TURN_SIGN*err*.58f));
            d->sprint=d->fwd>.95f && len>2.3f && H->frame>=d->reloadUntil;
#if defined(BF_SPATIAL_LIVE) && defined(BF_SPATIAL) && defined(BF_ARENA)
            bpl_motion(i,so,pos,d,yaw,tangent);
#endif
            return;
        }
    }
    if(d->mode==3 && !d->manual && !g_gliding[i] && !g_inCover[i] && a<1.5f)
        d->turn=fmaxf(-1,fminf(1,TURN_SIGN*err*.34f));
    if(d->mode==3 && !d->manual && bf_exiting(i)){
        float len=hypotf(dx,dz);
        if(len>.05f){
            float forward=(dx*sinf(yaw)+dz*cosf(yaw))/len;
            d->fwd=forward;d->strafe=bp_strafe_input((dx*cosf(yaw)-dz*sinf(yaw))/len);
            d->turn=fmaxf(-1,fminf(1,TURN_SIGN*err*.48f));
            d->sprint=forward>.94f && len>2.3f && H->frame>=d->reloadUntil;
            return;
        }
    }
""")
    before(1079, """
#define BF_FIELD 1
#include "field.h"
static int bf_pressure(int,BotDrive *);
static int bpcg_drive(int,BotDrive *);
static void bp_cross_drive(int,BotDrive *);
static void bp_gap_jump(int,BotDrive *);
#include "hit_zone.h"
static void bf_team_drive(int,BotDrive *);
static void bf_coop_tick(void);
""")
    before(809,"static void bf_unstick(int,char *,BotDrive *,const float *,float *,float *);")
    before(809,"static void bp_corner(int,char *,BotDrive *,const float *,float *,float *,int);")
    before(809,"""#if defined(BF_SPATIAL_LIVE) && defined(BF_SPATIAL) && defined(BF_ARENA)
static int bpw_pass(int,char *,BotDrive *,const float *,float *,float *);
#endif""")
    before(830,"    if(!fine)bf_unstick(i,so,d,pos,&wx,&wz);\n    bp_corner(i,so,d,pos,&wx,&wz,fine);")
    before(830,"""#if defined(BF_SPATIAL_LIVE) && defined(BF_SPATIAL) && defined(BF_ARENA)
    if(bpw_pass(i,so,d,pos,&wx,&wz)){fine=1;last=0;}
#endif""")
    lines[1092-1]=lines[1092-1].replace("float fwd = d->fwd;", """
        bf_team_drive(i,d);
        int bf_fire=bf_pressure(i,d);
        float fwd = d->fwd;""")
    before(1097,"        if(bf_fire && nact<5)acts[nact++]=ACT_FIRE;")
    before(6878,"    bf_coop_tick();")
    # Observe the existing vehicle scan before its normal name filter.
    # Gadgets stay separate from all ride/repair/driver logic.
    before(2327,"static void bpcg_scan(int);")
    before(2333,"        bpcg_scan(n);")
    before(2823,"static void bpcg_place(int,char *,int,int,int);")
    before(2831,"static int bpd_managed(int);")
    before(2831,"static int bpd_release(int,char *);\nstatic int bps_release(int,char *);")
    before(2831,"static int bc_restored(int,char *,unsigned);")
    before(2833,"    if(bpd_managed(i))return;")
    lines[2868-1]=lines[2868-1].replace("t >= 50 && t < 70","t >= 50 && t < 70 && bps_release(i,so) && bpd_release(i,so)")
    before(2872,"            if(t>=130 && t<=360 && bc_restored(i,so,t)){g_placeAt[i]=0;continue;}")
    before(2849,"    if(kind==1 || kind==2)bpcg_place(i,so,kind,act,team);")
    before(2559,"""#include "stock.inc"
static void bf_request(int,char *,int);
static int bf_claimed(char *,int);
static char *bf_patient[MAX_BOTS];
static int bf_capacity[MAX_BOTS];
static void bf_new_life(int,char *);
""")
    before(2565,"""        if(bf_patient[i]!=so)ammoAt[i]=healAt[i]=0;
        bf_new_life(i,so);""")
    before(2569,"        dry |= bf_low_rocket(i);")
    lines[2571-1]='            bot_log("field: ammo request b=%d launcher=%d",i,bf_launcher(pl));\n'
    before(2571,"            bf_request(i,so,ORD_NEED_AMMO);")
    before(2571,"            bf_signal(player_team(pl),2,0);")
    before(2577,"            bf_request(i,so,ORD_NEED_MEDIC);")
    before(2577,"            bf_signal(player_team(pl),0,0);")
    before(3075,"""        if(!bp_scrapping[i])bf_vehicle_seen[i]=H->frame;
        if(bf_gadget_count(pl,la)==0)continue;""")
    before(3039,"""                if(bf_launcher(pl)==0){end_rocket(i,"launcher empty");continue;}""")
    before(3076,"            if(!bp_scrapping[i])bf_signal(player_team(H->bots[i]),1,0);")
    before(4349,"            bf_signal(player_team(H->bots[i]),1,0);")
    lines[2554-1]="#define SELF_REQUEST_COOLDOWN (17 * 60)\n"
    lines[2590-1]=lines[2590-1].replace("static void orders_tick(void)", """
#include "relief.inc"
#include "priority.inc"
static void bf_new_life(int i,char *so){
    if(bf_patient[i]!=so){
        bf_patient[i]=so;bf_need[i][0]=bf_need[i][1]=0;bf_capacity[i]=0;
        bf_vehicle_seen[i]=0;bf_used_gear[i]=(BFSpent){0};
        bf_watch[i][1].until=bf_watch[i][2].until=0;
        bf_recent[i][1]=bf_recent[i][2]=0;
    }
}
static void orders_tick(void)""")
    # Native Q needs are fanned out by the game, one message per listener.
    # Collapse these before the eight-event queue fills. Explicit @ chat
    # commands enter elsewhere and preserve the requested target.
    before(208,"static void bf_native_order(char *,char *,unsigned);")
    lines[382-1]="""        if(s1)bf_native_order((char *)(s1-0x13d0),
            s2?(char *)(s2-0x13d0):NULL,rd32(m+0x60));
"""
    before(2592,"    bf_priority();")
    # Pickup steering is independent of the carrier’s route.
    before(809,"static int g_giveOn[MAX_BOTS];")
    before(809,"static char *g_pickPack[MAX_BOTS];\nstatic int bf_handoff(const float *,const float *);")
    before(851,"""
    if(d->mode==1 && g_pickPack[i] && !g_gliding[i] && !d->enemy && dist<7.5f &&
       H->frame>=d->vaultUntil && H->frame>=d->sideUntil &&
       bf_handoff(pos,(float[]){tx,g_driveTy[i],tz})){
        /* Aim directly at a visible box instead of a nearby route node.
           Brake before turning. A pure lateral command can drift out. */
        float a=bp_arc(bp_sight_turn+i,so,H->frame,atan2f(fdx,fdz),yaw,1);
        d->fwd=fabsf(a)>.65f?.10f:dist<2.6f?.48f:.96f;
        d->strafe=0;d->sprint=0;d->turn=fmaxf(-1,fminf(1,TURN_SIGN*a*.90f));
        return;
    }
""")
    lines[820-1]=lines[820-1].replace("stop = 3.0f","stop = g_giveOn[i]?1.8f:3.0f")
    # Prefer the persistent box in the quick-drop slot. Never sacrifice
    # the second gadget (especially the defibrillator) for it.
    before(1114,"""#include "smoke.h"
static int bf_kit_grenade(char *);
static float bf_screen_need(int,int,int,int);
static int bc_gear_variant(int,int,int);
static int player_squad(char *);
static int bf_want_beacon(int,int,int);
static float bp_siege_level(int);
static unsigned bf_smoke_kit_at[MAX_BOTS];""")
    before(1280,"""    int kitVariant=bc_gear_variant(b,team,gearRow);
    if(kitVariant==1)gearRow=1;""")
    before(1281,"""    int wantBeacon=gearRow==3 && bf_want_beacon(b,team,player_squad(pl));
    if(kitVariant==2)keepKit=g_kitOkFor[b]==pl && gear_entry(pl,kClassGear[2][0]) &&
        kit_gadget_action(pl,"/u_mp_aps");
    if(wantBeacon)keepKit=g_kitOkFor[b]==pl && kit_gadget_action(pl,"beacon");
    int seekSmoke=kits && cls<4 ? bf_screen_roll(gearRow,bf_screen_need(b,team,player_squad(pl),gearRow),
        bf_smoke_kit_at[b],H->frame,bf_mix(1301u*b+team*1181u+H->frame/1800)) : 0;
    if(seekSmoke && (!keepKit || bf_kit_grenade(pl)!=BF_SMOKE)){
        keepKit=0;bf_smoke_kit_at[b]=H->frame;
    }""")
    lines[1287-1]="""
            if(wantBeacon && tries<48){
                int beacon=kit_gadget_action(pl,"beacon");
                if(beacon && (tries>=9 || kit_gadget_action(pl,"/u_ugs") ||
                    kit_gadget_action(pl,"/u_claymore"))){ok=1;break;}
            }else
            if(kitVariant==2 && tries<48){
                int slot=gear_entry(pl,kClassGear[2][0]),aps=kit_gadget_action(pl,"/u_mp_aps");
                if(slot && aps && slot!=aps && (tries>=30 || kit_gadget_action(pl,"ammobag")==slot) &&
                   (tries>=seekSmoke || bf_kit_grenade(pl)==BF_SMOKE)){
                    ok=1;break;
                }
            }else if((ok=class_gear_ok(pl,gearRow))){
                int grenade=gearRow==0 || tries<seekSmoke?bf_kit_grenade(pl):BF_UNKNOWN;
                if(tries>=seekSmoke || grenade==BF_SMOKE){
                    if(gearRow!=0 && gearRow!=2)break;
                    int box=kit_gadget_action(pl,gearRow==2?"ammobag":"/u_medkit");
                    int quick=gear_entry(pl,kClassGear[gearRow][0])==13;
                    if(gearRow==2 && box && tries>=45)break;
                    if(bf_accept_kit(gearRow,box==13,quick,grenade,tries))break;
                }
                ok=0;
            }
"""
    before(2590,"static int g_reviving[MAX_BOTS];")
    before(2446,"""static char *br_only;
static int br_order(int);
static void br_ack(int,char *,int);
static void br_board_call(int);
static void br_ride_arrived(int,char *);""")
    before(2593,"        if(br_order(k) || bf_priority_order(k))continue;")
    before(2637,"    br_only=NULL;")
    before(2476,"        if(br_only && H->bots[j]!=br_only)continue;")
    before(2479,"""            if(bot_index(sender)>=0 && (DRIVE(j)->manual || DRIVE(j)->enemy ||
               g_giveOn[j] || g_boardUntil[j] || g_gliding[j]))continue;""")
    lines[2480-1]=lines[2480-1].replace("if (d < bestD)", "if(d<GETIN_RADIUS && player_squad(sender)>0 && player_squad(sender)==player_squad(H->bots[j]))d*=.6f; if (d < bestD)")
    before(2498,"        if(n==0)br_ack(i,sender,0);")
    lines[2506-1]=lines[2506-1].replace("H->bots[i] != sender","(!br_only || H->bots[i]==br_only) && H->bots[i] != sender")
    before(3633,"        if(br_only && H->bots[i]!=br_only)continue;")
    before(3631,"    for(int a=0;a<H->botCount;a++)if(g_rideFor[a]==caller && g_rideUntil[a]>H->frame)return;")
    lines[3636-1]=lines[3636-1].replace("vehicle_free_seats(v, caller) < 2","vehicle_free_seats(v, caller) < 1")
    lines[3642-1]=lines[3642-1].replace("120 * 60","20 * 60")
    before(3643,"    br_ack(best,caller,1);")
    before(3692,"            br_board_call(i);")
    before(4003,"        if(!so || !player_vehicle(pl) || H->frame>g_rideUntil[i])g_rideFor[i]=NULL;")
    before(4040,"""            if(!bf_member(c) || player_team(c)!=player_team(pl) || !player_soldier(c)){
                g_rideFor[i]=NULL;continue;
            }
            if(!g_rideWaitAt[i])safe_read(player_soldier(c)+OFF_SOLDIER_POS,g_ridePos[i],12);""")
    lines[4040-1]=lines[4040-1].replace("15 * 60","5 * 60")
    lines[4044-1]=lines[4044-1].replace("g_rideWaitAt[i] = H->frame;","g_rideWaitAt[i] = H->frame;br_ride_arrived(i,c);")
    before(4472,"        if(player_vehicle(H->bots[r->driver])==v && !r->leaveAt && coming)br_board_call(r->driver);")
    before(4736,"        if(br_only && H->bots[j]!=br_only)continue;")
    before(4743,"    if(best>=0)br_ack(best,caller,0);")
    before(5817,"""    int channel=(unsigned char)*text;
    int byTeam=channel==3?1:channel==4?2:channel==2?-1:0;
    if(byTeam)text++;
    if(br_chat(who,text,byTeam) || text[0]=='@')return;""")
    before(2606,"""            int bf_kind=slot==0?2:1;
            if(bf_claimed(g_ord[k].from,bf_kind))break;
            int needer=bot_index(g_ord[k].from);
            if(needer>=0 && needer<H->botCount && bf_recent[needer][bf_kind]>H->frame)break;
            if(act && (!bf_giver(b) || bf_gadget_count(H->bots[b],act)==0))act=0;""")
    lines[2609-1]="                float fp[3], bd=1e8f;\n"
    lines[2616-1]="                        if(!bf_giver(q) || !(qa=bf_carrier(H->bots[q],slot)))continue;\n"
    before(2618,"""
                        int requester=bot_index(g_ord[k].from);
                        if(requester>=0 && !bf_call_safe(sqrtf(dd),fp[1]-qp[1],
                             g_hitAt[q]?H->frame-g_hitAt[q]:0xffffffffu,0))continue;
                        if(requester<0 && (dd>3600 || fabsf(fp[1]-qp[1])>4))continue;
                        if(slot==2 && requester>=0 && bf_low_rocket(requester) &&
                           kit_gadget_action(H->bots[q],"ammobag")==qa)dd*=.55f;
                        if(player_squad(g_ord[k].from)>0 && player_squad(H->bots[q])==player_squad(g_ord[k].from))dd*=.77f;
                        if(bf_style(q,player_team(H->bots[q]))==BF_TEAM)dd*=.75f;
""")
    before(2622,"""
            if(!player_soldier(g_ord[k].from))break;
            bf_save_route(g);\n            bf_jobs[g]=(BFJob){g_ord[k].from,player_soldier(g_ord[k].from),player_soldier(H->bots[g]),
                               bf_kind,H->frame,H->frame,1e6f};
""")
    # Replace the entire stationary follow/aim/throw sequence, including its timers.
    lines[2638-1:2660]=["    bf_delivery_tick();\n"]+[""]*22
    before(4649,"static int bf_pick_kind[MAX_BOTS];")
    before(4647,"    g_driveTy[i]=NAN;")
    before(4668,"""            g_driveTy[i]=pp[1];
            g_hold[i]=g_aimPtOn[i]=d->aimOn=0;""")
    before(4654,"""        bf_check_gain(i,so);
        if(g_pickPack[i] && (!so || g_resMaxSo[i]!=so)){
            end_pickup(i,"life ended");
        }""")
    for n in (4640,4658):
        lines[n-1]=lines[n-1].replace("player_ammo(","bf_primary(")
    before(4640,"    if(kind==PACK_AMMO && (bf_low_rocket(i) || bf_rounds(so,6)==0 || bf_missing_gear(i,so)))return 1;")
    lines[4663-1]="""
            if(!free){
                if(!g_reviving[i] && !g_inCover[i] && !g_repVeh[i] && !g_rocketVeh[i])
                    end_pickup(i,"interrupted");
                else {g_pickPack[i]=NULL;g_pickStandUntil[i]=0;}
                continue;
            }
"""
    lines[4666-1]="""
            if(g_pickStandUntil[i]){
                d->mode=0;d->fwd=d->strafe=d->sprint=0;
                if(!bf_watch[i][bf_pick_kind[i]].until || H->frame>=g_pickStandUntil[i])
                    end_pickup(i,"observation ended");
                continue;
            }
"""
    lines[4667-1]="""
            if(hypotf(me[0]-pp[0],me[2]-pp[2])<1.75f && bf_handoff(me,pp)){
                int kind=bf_pick_kind[i];
                g_pickStandUntil[i]=H->frame+(kind==PACK_AMMO?180:88);
                g_pickUntil[i]=g_pickStandUntil[i]+1;
                bf_observe(i,kind);
                bot_log("field: pickup b=%d kind=%d",i,kind);
                d->mode=0;d->fwd=d->strafe=d->sprint=0;continue;
            }
"""
    lines[4672-1]="        char *best=NULL;float bd=16.f;int team=player_team(pl),chosen=0;\n"
    lines[4681-1]="            if(done || !bf_handoff(me,pp))continue;\n"
    before(4682,"            chosen=g_packKind[k];")
    before(4685,"        bf_pick_kind[i]=chosen;bf_observe(i,chosen);g_pathN[i]=g_pathAt[i]=0;")
    before(5461,"""        if(!g_rocketVeh[i] && !g_nadeAt[i] && !g_pickPack[i] &&
           br_moves[i].rank<8 && bf_supply_route(i,so,d,pos))continue;
        if(bf_rendezvous(i,pos))continue;""")
    before(5446,"""#ifdef BF_ARENA
static void v2_tick(void);
static int v2_order(int,const float *);
#endif""")
    lines[5449-1]=lines[5449-1].replace("bp_travel_sample();","""bp_travel_sample();
#ifdef BF_ARENA
    v2_tick();
#endif""")
    lines[5461-1]=lines[5461-1].replace("if(bp_shift(i,pos))", """
        if(g_hold[i] && g_secFlag[i]>=0 && g_secFlag[i]<g_flagN && flag_ours(g_secFlag[i],team)){
            g_hold[i]=0;g_perchK[i]=-1;g_secFlag[i]=-1;
            if(!d->enemy && g_aimPtOn[i]==1)g_aimPtOn[i]=d->aimOn=0;
        }
        if(bp_respond(i))continue;
#ifdef BF_ARENA
        if(v2_order(i,pos))continue;
#endif
        if(bp_shift(i,pos))""")
    before(1079,"""#ifdef BF_ARENA
static void v2_drive(int,BotDrive *);
#if defined(BF_SPATIAL) && defined(BF_SPATIAL_LIVE)
static void bpw_release(int,BotDrive *);
#endif
#endif""")
    before(1093,"""#ifdef BF_ARENA
        v2_drive(i,d);
#endif
        bp_gap_jump(i,d);
        bp_cross_drive(i,d);
#if defined(BF_ARENA) && defined(BF_SPATIAL) && defined(BF_SPATIAL_LIVE)
        bpw_release(i,d);
#endif
        if(!bf_fire)bf_fire=bpcg_drive(i,d);
        fwd=d->fwd;""")
    before(5629,"""#ifdef BF_ARENA
#include "arena_host.inc"
#endif""")
    before(809,"static unsigned bps_brace[MAX_BOTS],g_placeAt[MAX_BOTS],g_pathAt[MAX_BOTS];")
    before(4601,"static int bps_scan(const float *,int,int);")
    lines[4626-1]="                if(fabsf(sp3[1]-pp[1])>1.65f)continue;\n"+lines[4626-1]
    before(4629,"            team=bps_scan(pp,kind,team);")
    before(827,"    if(H->frame<bps_brace[i] && !d->manual && !d->enemy && g_placeAt[i]){d->turn=d->fwd=d->strafe=0;d->sprint=0;return;}")
    before(6873,"    bf_offer();bps_beacons();bpd_tick();bpcg_tick();bpu_tick();")
    before(4238,'#include "ordnance.inc"')
    before(4318,"    bf_verify_use(i,so);if(so && so!=g_nadeSoldier[i])bf_inventory(i,pl);")
    before(4337,"        if(!g_placeAt[i] && !g_reviving[i] && bp_since_hit(i)>=105 && bf_throw_plan(i,me))continue;")
    before(5446,'#include "recovery.inc"')
    lines[5446-1]=lines[5446-1].replace('#include "strategy.inc"', '#include "strategy.inc"\n#include "combined.inc"')
    lines[5446-1]=lines[5446-1].replace('#include "combined.inc"', '#include "combined.inc"\n#include "radio.inc"\n#include "radio_host.inc"')
    lines[5446-1]=lines[5446-1].replace('#include "radio_host.inc"', '#include "radio_host.inc"\n#include "fleet_radio.inc"')
    lines[5446-1]=lines[5446-1].replace('#include "radio.inc"', 'static int bpr_order(int,const float *,int);\n#define BP_ROUTE_FIELD 1\n#include "radio.inc"\n#include "route_host.inc"')
    lines[5449-1]=lines[5449-1].replace("bp_strategy();","bpr_start();bpc_tick();br_leaders();bp_strategy();br_tick();bp_help_tick();")
    before(5461,"        if(bp_help_route(i,pos))continue;")
    lines[5461-1]=lines[5461-1].replace("if(bp_respond(i))continue;", """if(br_moves[i].rank>=8 && br_move(i,pos))continue;
        if(bp_respond(i) || (br_moves[i].rank<8 && br_move(i,pos)))continue;
        int raidTarget=bp_raid_goal(i);
        if(!bp_raid_local(raidTarget,team,pos)){
        if(bpr_grid.nodes && bpr_order(i,pos,raidTarget>=0?raidTarget:bp_strategy_goal(team,player_squad(H->bots[i]))))continue;
        if(bp_break_march(i,pos))continue;
        if(raidTarget<0 && bp_wing_order(i,pos))continue;""")
    # A same-floor raider hands the very same flag to the local capture
    # routine. Do not retask a lone scout to a distant overwatch perch.
    lines[5461-1]=lines[5461-1].replace("if(bp_team_move(i,pos))continue;",
        "if(bp_team_move(i,pos))continue;\n        }")
    lines[5489-1]=lines[5489-1].replace("int high=(marksman", "int high=raidTarget<0 && (marksman")
    # Preserve the stock reader's observed slot. An owner-only fallback does
    # not tell us which weapon actually switched into the soldier's hands.
    lines[5540-1]="static int bc_ammo(char *pl,int *mag,int *reserve,int *slot)\n"
    before(5542,"    if(slot)*slot=-1;")
    before(5552,"                    if(slot)*slot=sl;")
    before(5565,"static int player_ammo(char *pl,int *m,int *r){return bc_ammo(pl,m,r,NULL);}")
    before(5629,'#include "teamplay.inc"\n#include "intel.inc"\n#include "pursuit.inc"\n#include "countergear.inc"\n#include "deployable.inc"\n#include "close_arms.inc"')
    before(5634,"""#ifdef BF_FIELD
        if(bc_pending(i,so,d))continue;
#endif""")
    before(5691,"""#ifdef BF_FIELD
            if(bc_idle(i,so,d))continue;
#endif""")
    lines[5747-1]="""#ifdef BF_FIELD
        int mag=-1,res=-1,held=-1,haveAmmo=bc_ammo(H->bots[i],&mag,&res,&held);
        if(bc_decide(i,so,d,bp_es,me,eye,ep,&current,held,mag,res))continue;
#else
"""+lines[5747-1]+"#endif\n"
    before(5713,"""#ifdef BF_FIELD
        bf_note(i,so,player_team(H->bots[i]),bp_ep,H->frame,BF_EYE);
        bpu_see(i,so,player_team(H->bots[i]),bp_ep,bp_es);
#endif""")
    before(2798,"        if(!best->player || best->medic || best->released || best->removed)continue;")
