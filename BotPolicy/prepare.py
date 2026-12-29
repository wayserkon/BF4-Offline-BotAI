"""Prepare a private staging copy of the supported Battl4Bots source tree."""
import argparse
import hashlib
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parent
COMMIT = "09e44188bec9c7078d594266778b03a9c60f40d5"
CORE_SHA = "cc060a914469eb3e7ea1717c5ced34a6ba0749ea7d2b51cd8fc1e36120f9741f"

# References are line numbers in the exact LF-normalized core.c above.
# Keep the upstream loader, health, damage and engine spawn request intact.
def render(source):
    raw = source.read_bytes().replace(b"\r\n", b"\n")
    if hashlib.sha256(raw).hexdigest() != CORE_SHA:
        raise SystemExit("Unsupported core.c. Expected upstream commit " + COMMIT)
    lines = raw.decode("utf-8").splitlines(keepends=True)
    def before(n, code):
        lines[n-1] = code.strip("\n") + "\n" + lines[n-1]

    # The voice-event branch only dumps raw receiver addresses. The order
    # queue and the voice playback path are separate and remain active.
    lines[386-1:390]=[""]*5
    # The passive passenger watchdog has a three-second timeout. Stagger
    # checks, leaving interact, explicit dismount and boarding at full rate.
    before(2534,"        if((H->frame+i)%6)continue;")

    lines[681-1:689]=['#include "bearing.h"\nstatic BPTurn bp_nav_turn[MAX_BOTS],bp_sight_turn[MAX_BOTS];\n']+[""]*8
    lines[834-1:836]=[""]*3
    before(809,"static BPScanMove bp_scan_move[MAX_BOTS];")
    lines[843-1:847]=["""    float err=bp_scan_arc(bp_scan_move+i,bp_nav_turn+i,so,H->frame,want,yaw,dx*dx+dz*dz,
        d->mode==3 && !d->manual && !d->enemy && !fine && !g_gliding[i] && !g_inCover[i] && !bf_exiting(i));
"""]+[""]*4
    lines[1063-1:1066]=["        float err=bp_arc(bp_sight_turn+i,so,H->frame,wy,yaw,d->manual || !g_hold[i]);\n"]+[""]*3
    before(1028, """
static unsigned char g_hold[MAX_BOTS];
#include "handling.h"
static BPHandling bp_hand[MAX_BOTS];
static BPTurret bp_mount[MAX_BOTS];
static BPAim bp_aim[MAX_BOTS];
#include "gaze.h"
static BPGaze bp_gaze[MAX_BOTS];
static int bpg_trial;
""")
    # Use this frame's exact fire solution.
    before(1038, """
    BPAim *aim=bp_aim+i;
    if(d->enemy && aim->frame==H->frame && aim->enemy==(uintptr_t)d->enemy && g_aimPtOn[i]!=2){
        float az=aim->yaw;
        if(az>0)az-=6.2831853f;
        if(yaw>0)yaw-=6.2831853f;
        float err=bp_arc(bp_sight_turn+i,so,H->frame,az,yaw,1);
        BPGaze *s=bp_gaze+i;
        float pe=PITCH_UP*aim->pitch-pitch;
        d->turn=TURN_SIGN*bpg_motor(bpg_w,err,pe,s->vx,s->tx,s->speed,s->range,5);
        g_pitchCmd[i]=PITCH_SIGN*bpg_motor(bpg_w,pe,err,s->vy,s->ty,s->speed,s->range,12);
        if(bpg_trial && (H->frame+i)%9==0)
            bot_log("gaze: %u %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f",H->frame,i,err,pe,
                s->vx,s->vy,s->tx,s->ty,bpg_error(s->speed));
        g_pitchCmdOn[i]=1;
        return;
    }
""")
    # Don't reissue Get In every other frame after failed boarding. With
    # a destination, take the normal drive-to-flag path. Otherwise idle
    # briefly. Only change bot taxi jobs, never a player's orders.
    before(3659,"""
    static char *bp_ride[MAX_BOTS];
    static unsigned bp_empty_at[MAX_BOTS];
    if(bp_ride[i]!=veh){bp_ride[i]=veh;bp_empty_at[i]=0;lastBest[i]=NULL;}
""")
    before(3665,"""
    if(!g_taxiPh[i] && bp_empty_at[i]){
        if(f>=0)g_taxiPh[i]=2;
        else if(H->frame-bp_empty_at[i]<180){DRIVE(i)->fwd=DRIVE(i)->turn=0;return;}
        bp_empty_at[i]=0;
    }
""")
    lines[3703-1]="""
            bp_empty_at[i]=H->frame;
            lastBest[i]=NULL;
            bot_log("policy: empty taxi bot=%d flag=%d",i,f);
"""
    # The original passenger search cache was scoped to phase 0.
    before(3658,lines[3666-1])
    lines[3666-1]=""
    # Projectile travel follows the slant range. Keep the horizontal span
    # in the denominator of the final elevation angle, after applying lead.
    for line in (3800,3906):
        lines[line-1]=lines[line-1].replace("tf = hd /", "tf = hypotf(hd,tp[1]-gp[1]) /")
    lines[3802-1]=lines[3802-1].replace("ay - gp[1], hd", "ay - gp[1], hypotf(ax-gp[0],az-gp[2])")
    before(3819, """
    bp_turret(&bp_mount[i],i+1,(uintptr_t)g_tgGun[i],(uintptr_t)t,g_tgCoax[i]?1:0,
              GetTickCount(),gp,tp,yaw,&ey,&ep);
""")
    before(3910, """
        bp_turret(&bp_mount[i],i+1,(uintptr_t)g_gnGun[i],(uintptr_t)t,2,
                  GetTickCount(),gp,tp,atan2f(gf[0],gf[2]),&ey,&ep);
""")
    # In a local single-player room leave one free seat for the joining player.
    lines[2020-1] = "#define HUMAN_SLOTS_PER_TEAM 0\n"
    # First load only: cached maps need no fresh grid construction. Never
    # use a potentially stale level name on rotation or build a partial grid.
    before(1715, """
    static unsigned bp_boot;
    static int bp_cacheTried;
    if(!bp_boot)bp_boot=H->frame;
    if(g_nav)bp_cacheTried=1;
""")
    before(1720, """
        if(!bp_cacheTried && H->frame-bp_boot<840 && g_flagN>=2 && H->frame-s_lvlAt>=180 &&
           H->frame%30==0 && tryAt>H->frame && tryAt-H->frame<=780){
            char lv[64]="",mode[64]="";
            chat_level_code(lv,sizeof lv);chat_game_mode(mode,sizeof mode);
            if(lv[0] && !strcmp(mode,"ConquestLarge0")){
                bp_cacheTried=1;
                cmd_navbuild("load");
                if(g_nav){
                    bot_log("policy: opening cache ready frame=%u flags=%d",H->frame,g_flagN);
                    return;
                }
            }
        }
""")
    before(2054, "    if(want>bp_bot_limit())want=bp_bot_limit();")
    before(2048, """
static int bp_reserved_team(void);
static int bp_bot_limit(void){
    return GetEnvironmentVariableA("BF4_TRIAL_STOP",NULL,0)>0?MAX_BOTS:MAX_BOTS-1;
}
""")
    before(2067, """
        else if(s1==s2 && target[2]<room[2])target[2]++;
        else if(s1==s2 && target[1]<room[1])target[1]++;
""")
    before(2068, """
    int seat=bp_reserved_team();
    if(seat && humans[seat]==0 && target[seat]>0 && target[seat]>=cap)
        --target[seat];
""")
    before(1250,"""
static unsigned bp_spawned[MAX_BOTS];
""")
    before(1313,"    if(player_soldier(pl))bp_spawned[b]=H->frame;")
    before(2128, """
#include "tempo.h"
#include "deployable.h"
static int flag_ours(int k,int team);
static float bp_return_score(int i,char *so,const float *p,float score);
static float bp_raid_drive(int i);
static float bp_foothold(int team,const float *pos);
static float bp_infiltration(int team,int squad);
static float bp_disengage(int i);
static float bp_relay_value(int i,int j,int t,int sq,const float *p,float *cost);
static int bp_live_beacon(int team,int sq,const float *pos);
static int is_pilot_bot(int i);
static float bp_relay_offer(int i);
""")
    before(2133,"""
    int pick=-1;
    float best=1e9f;
    BPRaidPool raid={0};
    unsigned seed=bf_mix((i+1u)*0x85ebca6bu+H->frame/120u);
""")
    before(2139,"""
        BotDrive *mate=DRIVE(j);
        if(mate->stuckN>=2 && hypotf(p[0]-mate->sx,p[2]-mate->sz)<3.f)continue;
""")
    lines[2144-1]="""
        if(closeBy)continue;
        float score=1e6f;
        for(int k=0;k<g_flagN;k++){
            float point[3];
            if(flag_ours(k,team) || !flag_pos(k,point))continue;
            score=fminf(score,hypotf(point[0]-p[0],point[2]-p[2]));
        }
        score=bp_return_score(i,so,p,score);
        if(score<best){best=score;pick=j;}
        /* All upstream team, squad, navigation, combat and reuse checks
           have passed. Never pass a gadget pointer as a spawn point. */
        float drive=0,cost=score;
        if(score>=0 && score<1e6f && !DRIVE(i)->manual && !mate->manual &&
           !is_pilot_bot(i) && !is_pilot_bot(j)){
            drive=bp_relay_value(i,j,team,sq,p,&cost);
        }
        bp_raid_offer(&raid,j,drive,cost,bf_mix(seed+7919u*(j+1u)));
"""
    lines[2146-1]="""
    int chosen=bp_raid_pick(&raid,pick,best,bf_mix(seed));
    /* The synchronous dispatcher logs the result as "policy: deploy".
       A different mate or a failed request is not a confirmed squad spawn. */
    if(raid.sum>0)
        bot_log("policy: raid_request bot=%d team=%d mate=%d squad=%d frame=%u candidate=%d drive=%.2f nearest=%d chance=%.3f",
                i,team,chosen,sq,H->frame,raid.slot,raid.drive,pick,bp_raid_chance(&raid,pick,best));
    return chosen;
"""
    before(2148,'#include "roster.inc"\n#include "deploy_host.inc"')
    # Interleave first deployment and roster creation. Don't change player
    # timers, revive eligibility, or the steady-state request budget.
    lines[2151-1]="""
    if(!g_pseudoMgr)return;
    if(H->frame-last<20){
        if(H->frame-last==10 && H->botCount>0 && team_capacity())goto bp_deploy;
        return;
    }
"""
    before(2198,"    return;\nbp_deploy:")
    lines[2212-1:2218]=["    bp_deploy_one();\n"]+[""]*6
    before(2153, """
    if(H->frame % 120 < 20) {
        char bp_path[MAX_PATH+64]; bot_count_file(bp_path,sizeof bp_path);
        FILE *f=fopen(bp_path,"r");
        if(f){int n;if(fscanf(f,"%d",&n)==1 && n>=0 && n<=bp_bot_limit())WANTED=n;fclose(f);}
    }
""")
    # A paddle release isn't proof of a revive. Don't call the upstream
    # disabled forced-revive path. Keep ordinary redeployments separate.
    before(2674,'#include "medic.h"\nstatic BPRetired bp_retired[MAX_BOTS];')
    lines[2674-1]=lines[2674-1].replace("unsigned shockAt;","unsigned shockAt, released; char *helper; int removed;")
    before(2678,"""
static float bp_return_score(int i,char *so,const float *p,float score){
    for(int k=0;k<64;k++){
        Downed *e=&g_downed[k];
        if(e->player!=H->bots[i] || !e->released || e->removed ||
           e->team!=player_team(H->bots[i]))continue;
        float d=hypotf(p[0]-e->pos[0],p[2]-e->pos[2]);
        return bp_return_cost(score,d,p[1]-e->pos[1],e->helper==so,H->frame-e->released);
    }
    return score;
}
""")
    before(1079,"static void bp_rescue_drive(int,BotDrive *);")
    before(1092,"        bp_rescue_drive(i,d);")
    before(1079,"static void bp_charge_sample(int,const int *,int);")
    before(1108,"        bp_charge_sample(i,acts,nact);")
    before(2678,"""
static unsigned bp_charge_frames[MAX_BOTS];
static void bp_charge_sample(int i,const int *acts,int count){
    if(!g_reviving[i] || g_revStep[i]!=2)return;
    for(int k=0;k<count;k++)if(acts[k]==ACT_FIRE){bp_charge_frames[i]++;break;}
}
""")
    before(2714,"""
                    /* Native medics may act without the tactical module
                       ever issuing an input. Observe ALL returns, including
                       before this module considers a spawn request. */
                    if(!e->removed){
                        int slot=bot_index(p);
                        unsigned age=H->frame-e->at;
                        int spawned=slot>=0 && bp_spawned[slot] && H->frame-bp_spawned[slot]<=age;
                        int close=dd<36 && fabsf(sp[1]-e->pos[1])<=2.5f;
                        bot_log("policy: body_return bot=%d age=%u same=%d near=%d hp=%.1f deployed=%d released=%d",
                            slot,age,e->so==so,close,soldier_health(so),spawned,!!e->released);
                    }
                    if(e->released){
                        int b=bot_index(p);
                        int deployed=b>=0 && H->frame-bp_spawned[b]<=H->frame-e->released;
                        int nearBody=dd<36 && fabsf(sp[1]-e->pos[1])<=2.5f;
                        bot_log("policy: after_defib bot=%d deployed=%d near=%d same=%d elapsed=%u",
                                b,deployed,nearBody,e->so==so,H->frame-e->released);
                    }
""")
    before(2728,"    g_downed[q]=(Downed){0};")
    # An engine removal for navigation recovery is not a combat casualty.
    # Keep the ordinary wait record but never dispatch a medic to that spot.
    before(4382,"            bp_retired[i]=(BPRetired){(uintptr_t)H->bots[i],(uintptr_t)so,H->frame};")
    before(2730,"""
            int bi=bot_index(p);
            if(bi>=0 && bi<MAX_BOTS){
                g_downed[q].removed=bp_forced_exit(&bp_retired[bi],(uintptr_t)p,(uintptr_t)deadSo,H->frame) ||
                    (p==g_removingPl && H->frame-g_removingAt<15*60);
                bp_retired[bi]=(BPRetired){0};
                if(g_downed[q].removed){
                    bot_log("policy: noncombat removal bot=%d",bi);
                    continue;
                }
            }
""")
    before(2678,"static void bp_stop_screen(int);")
    before(2682,"    bp_stop_screen(i);g_driveTy[i]=NAN;")
    before(2799,"""
        g_driveTy[i]=best->pos[1];g_pathN[i]=0;g_pathAt[i]=0;
        bp_rescue_path[i]=(BPRescueProgress){bd,H->frame};
        bp_side_step[i]=(BPSide){0};
        d->sideUntil=d->backUntil=0;
        if(screen)continue;
""")
    before(851,"    if(bp_walk_to_body(i,d,pos,yaw))return;")
    before(809,"static int bp_walk_to_body(int,BotDrive *,const float *,float);")
    before(2744, """
#include "medic_host.inc"
static char *bp_escort[MAX_BOTS];
static unsigned bp_escort_at[MAX_BOTS];
""")
    before(2746,"""
    if(H->frame%60==0)for(int k=0;k<64;k++){
        Downed *e=g_downed+k;
        if(!e->player || e->removed || bot_index(e->player)>=0 || H->frame-e->at>DOWNED_WINDOW_FRAMES)continue;
        int nearby=0,freeMedics=0,clear=0;
        for(int j=0;j<H->botCount;j++){
            char *p=H->bots[j],*so=player_soldier(p);float pos[3];
            if(!so || player_team(p)!=e->team || !kit_gadget_action(p,"defib") ||
               !safe_read(so+OFF_SOLDIER_POS,pos,12) || bp_metres(pos,e->pos)>24)continue;
            nearby++;
            if(DRIVE(j)->manual || g_giveOn[j] || player_vehicle(p) || H->frame<bp_hold_off[j])continue;
            freeMedics++;
            if(bp_route_clear(j,pos,e))clear++;
        }
        bot_log("policy: player_down age=%u nearby=%d free=%d safe=%d assigned=%d released=%d",
            H->frame-e->at,nearby,freeMedics,clear,!!e->medic,!!e->released);
    }
""")
    # Replace the original shock branch entirely. Never invoke the disabled
    # engine function, including when an upstream console flag changes.
    lines[2755-1:2785]=[""]*31
    lines[2755-1]="""
            if(!safe_read(so+OFF_SOLDIER_POS,me,12)){end_revive(i,"missing position");continue;}
            bp_paddles(i,d,so,e,me);continue;
"""
    before(2746,"""
    int pending=0;
    for(int q=0;q<64;q++){
        Downed *e=g_downed+q;
        if(e->player && !e->removed && !e->medic && !e->released && H->frame-e->at<=DOWNED_WINDOW_FRAMES-46)
            pending|=1<<(e->team&3);
    }
""")
    lines[2788-1]="""
        if(!pending || !so || d->manual || g_giveOn[i] || g_gliding[i] ||
           H->frame<bp_hold_off[i] || player_vehicle(H->bots[i]) ||
           !(pending&(1<<(player_team(H->bots[i])&3))))continue;
        /* Check new casualties immediately. Stagger retries for the same ones. */
        static unsigned retry[MAX_BOTS],lastDown[MAX_BOTS];
        if(H->frame<retry[i] && lastDown[i]==bp_last_down)continue;
        retry[i]=H->frame+10;lastDown[i]=bp_last_down;
"""
    before(2688,"static unsigned bp_last_down;")
    before(2730,"            bp_last_down=H->frame;")
    before(2790,"        BPRescue selected={0};")
    lines[2793-1]=lines[2793-1].replace("!e->player", "e->removed || e->released || !e->player").replace(" - 120"," - 46")
    lines[2795-1] = """
            float height=fabsf(me[1]-e->pos[1]);
            if(!isfinite(dist+height) || dist>24 || height>2.5f || (dist<=3.25f && height>=.85f))continue;
            int escort=bp_escort[i]==e->player && H->frame-bp_escort_at[i]<270;
            int squad=player_squad(H->bots[i]),target=bot_index(e->player);
            int straight=dist<=.4f || bp_final_clear(me,e->pos);
            if(dist<=3.25f && !straight)continue;
            if(!bp_rescue_budget(dist,DOWNED_WINDOW_FRAMES-(H->frame-e->at),straight))continue;
            float priority=bp_rescue_cost(dist,straight,squad>0 && squad==player_squad(e->player),escort);
            if(target<0)priority=priority*.30f-9.f;
            if(priority>=bd)continue;
            BPRescue run={0};
            unsigned lane=bp_rescue_lane(i,me,e,&run);
            run.style=bp_rescue_style(lane,target<0,e->at,target);
            if(!run.style && !(lane && run.known && bf_screen_time(dist,H->frame-e->at) && bp_has_screen(i)))continue;
            if(!run.style)run.style=lane;
            selected=run;bd=priority;best=e;
"""
    before(2798,"""
        bd=bp_metres(me,best->pos);
        bp_screen_until[i]=0;
        int screen=(selected.style&BP_EXPOSED) && selected.known &&
            bf_screen_time(bd,H->frame-best->at) && bp_start_screen(i,me,best,&selected);
        if(!screen && (selected.style&BP_EXPOSED) && !(selected.style&(BP_RISK|BP_PLAYER)))continue;
        bp_rescue[i]=selected;memcpy(bp_rescue[i].start,me,12);
        bp_next_scan[i]=H->frame+12;g_prone[i]=0;
        d->firing=0;d->sprint=0;
        if(!screen)g_aimPtOn[i]=0;
        bot_log("policy: rescue_dispatch medic=%d target=%d distance=%.1f age=%u style=%u",
            i,bot_index(best->player),bd,H->frame-best->at,selected.style);
""")
    before(4110, r"""
#include "gun_host.inc"
#include "engagement.h"
static BPState bp_bots[MAX_BOTS];
static void *bp_threat[MAX_BOTS], *bp_owner[MAX_BOTS];
static DWORD bp_hit_time[MAX_BOTS];
static int bp_returning(int i, void *life, void *target, DWORD now) {
    return life && life == bp_owner[i] && target && target == bp_threat[i]
        && now - bp_hit_time[i] < 3000u;
}
""")
    # Movement, sound and interruptions use existing host actions.
    before(809, """
#include "response.h"
static unsigned char g_inCover[MAX_BOTS];
static void bp_look_drive(int i,BotDrive *d);
""")
    lines[858-1]="    d->sprint=bp_run(dist,a,g_inCover[i]) && (g_inCover[i] || H->frame>=d->reloadUntil);\n"
    before(1089,"        if(!d->manual && !d->mode && !d->enemy)d->turn=0;")
    before(1079,"static void bp_ledge(int,BotDrive *);\nstatic void bp_release_guard(int,BotDrive *);")
    before(1091,"        bp_release_guard(i,d);")
    before(1092,"        bp_ledge(i,d);\n        bp_look_drive(i,d);")
    # Bound each infantry search and resume from a partial route. The vehicle
    # planner has its own search limits; restore them after each call.
    lines[1948-1]="#define PLAN_BUDGET_PER_TICK 2\n"
    lines[1949-1]="#define PLAN_MS_PER_TICK 3.5\n"
    lines[1950-1]="#define PLAN_MS_AVG 2.0\n"
    before(1705,'#include "survey.inc"')
    before(809,"static int bpr_steer(int,char *,BotDrive *,const float *,float *,float *);")
    before(828,"    int fine=bpr_steer(i,so,d,pos,&wx,&wz);if(fine)last=0;else")
    before(849,"    if(fine)dist=fmaxf(dist,5);")
    before(1714,'    bp_survey_tick();')
    before(1967,"int bp_nav_previous_limit(void);")
    before(1967,'#include "layer.h"')
    before(1967,"""#if defined(BF_SPATIAL_LIVE) && defined(BF_SPATIAL) && defined(BF_ARENA)
#define BP_JOBS 1
static int g_brain;
#include "path_pool.inc"
#endif""")
    before(1602,"static unsigned bpn_post_serial;")
    before(1644,"        bpn_post_serial=g->serial;")
    before(1969,'    float bp_water[3];')
    before(1972,"""    static float bp_plan_y[MAX_BOTS]={[0 ... MAX_BOTS-1]=NAN};
    if(g_pathN[i] && isfinite(ty) && (!isfinite(bp_plan_y[i]) || fabsf(ty-bp_plan_y[i])>2.1f)){
        g_pathN[i]=0;g_pathAt[i]=0;
    }""")
    before(1976,"        bp_plan_y[i]=ty;")
    before(1978,"""
        if(bp_swim_origin(g_nav,pos,bp_water)){
            pos=bp_water;
            bot_log("policy: water start bot=%d",i);
        }
""")
    # A swimmer making measurable progress should not be removed simply
    # for remaining over deep water. Keep the upstream stalled timeout.
    before(4379,"""
        if(noNode && g_trapAt[i]==H->frame && bp_swim_origin(g_nav,p,np))g_noNodeAt[i]=0;
""")
    before(3267,"    if(bp_floor_goal(g_nav,g_twoLab,a,tx,ty,tz))return 1;")
    lines[1973-1]=lines[1973-1].replace("> 120","> (g_pathN[i] && g_pathK[i]+2<g_pathN[i]?126u+i%24:112u+i%16)")
    before(1980,"""
        int old_cap=bp_nav_previous_limit();
        float bp_leg=hypotf(tx-pos[0],tz-pos[2]);
        nav_set_max_expanded(bp_leg<28?6200:bp_leg<90?12000:18000);
#ifdef BP_JOBS
        n=bpn_plan(i,pos,tx,ty,tz);
        if(n<0){
            nav_set_max_expanded(old_cap);
            plan_spent(perf_now_ms()-_t0);
            goto follow;
        }
#endif
""")
    before(1992,"        nav_set_max_expanded(old_cap);")
    # Bound synchronous vehicle searches and keep the upstream boat mask.
    before(3404,"static unsigned bp_vleg[MAX_BOTS];")
    before(3406,"    bp_vleg[i]=0;")
    before(3423,"""        int cap=bp_nav_previous_limit(),partial=nav_partial_ok(),used=nav_partial_used();
        nav_set_max_expanded(bp_drive_limit(hypotf(tx-st[0],tz-st[2])));""")
    before(3425,"        bp_vleg[i]=n>0 && nav_partial_used();")
    before(3426,"""        nav_set_max_expanded(cap);nav_set_partial(partial);nav_set_partial_used(used);""")
    lines[3447-1]="""
    int oldCap=bp_nav_previous_limit(),oldPartial=nav_partial_ok(),oldUsed=nav_partial_used();
    float length=hypotf(gx-from[0],gz-from[2]);
    nav_set_max_expanded(bp_drive_limit(length));
    nav_set_partial(1);
"""
    before(3449,"""
    if(n && nav_partial_used())bp_vleg[i]=1;
    nav_set_partial(0);
    nav_set_max_expanded(4800);
""")
    lines[3464-1]="""
    if(n && nav_partial_used())bp_vleg[i]=1;
    nav_set_max_expanded(oldCap);nav_set_partial(oldPartial);nav_set_partial_used(oldUsed);
    if(n && bp_vleg[i])bot_log("policy: partial route bot=%d dist=%.0f",i,length);
"""
    before(3461,"        if(n && nav_partial_used())bp_vleg[i]=1;")
    lines[3550-1]="""
    float bp_shift=hypotf(g_vpathFor[i][0]-tx,g_vpathFor[i][1]-tz);
    int bp_last=bp_vleg[i] && g_vpathN[i]>0 && g_vpathK[i]>=g_vpathN[i]-1;
    float bp_end=bp_last?hypotf(g_vpath[i][3*(g_vpathN[i]-1)]-vp[0],
                            g_vpath[i][3*(g_vpathN[i]-1)+2]-vp[2]):1e6f;
    if(bp_drive_replan(H->frame-g_vpathAt[i],g_vpathN[i],bp_shift,bp_end) && plan_budget_left()){
"""
    lines[1996-1]=lines[1996-1].replace("> 600 || !n","> (n?900u:360u)")
    lines[2555-1]="#define SELF_HEAL_BELOW 70.0f\n"
    lines[2568-1]="""
        int dry = g_primaryDry[i];
        if(bf_primary(pl,&mag,&res)){
            if(res>0)g_primaryDry[i]=0;
            if(mag+res>bf_capacity[i])bf_capacity[i]=mag+res;
            dry=res==0 || bf_depleted(mag+res,bf_capacity[i]);
        }
"""
    before(2590,"""
static unsigned g_placeAt[MAX_BOTS],g_hitAt[MAX_BOTS];
static int bp_can_supply(int i){
    BotDrive *d=DRIVE(i);
    return !d->manual && !d->enemy && !g_placeAt[i] && !g_giveOn[i] && !g_inCover[i] &&
        !g_gliding[i] && !player_vehicle(H->bots[i]) && (!g_hitAt[i] || H->frame-g_hitAt[i]>100);
}
""")
    lines[2605-1]="""
            int slot=g_ord[k].type==ORD_NEED_AMMO?2:0;
            int g=-1, act=b>=0 && bp_can_supply(b) && player_soldier(H->bots[b]) &&
                player_team(H->bots[b])==player_team(g_ord[k].from)?gear_entry(H->bots[b],kClassGear[slot][0]):0;
"""
    lines[2609-1]="                float fp[3], bd=bot_index(g_ord[k].from)<0?3600:24*24;\n"
    lines[2616-1]="                        if(!bp_can_supply(q) || fabsf(qp[1]-fp[1])>4 || !(qa=gear_entry(H->bots[q],kClassGear[slot][0])))continue;\n"
    before(2852,"""
    g_inject[i].hash[0]=g_placeHash[i];g_inject[i].val[0]=1;g_inject[i].n=1;DRIVE(i)->swapAt=H->frame;
""")
    lines[2866-1]=""
    before(2877,"        if(bp_since_hit(i)<180 || H->frame<d->reloadUntil)continue;")
    # The rocket handler runs before the vehicle registry code.
    before(3006,lines[3083-1]+"""
static int vehicle_kind(char *);
static int bp_rocket_clear(int,const float *,const float *,float,float);
""")
    lines[3083-1]=""
    lines[3019-1]='            if(!safe_read(so+OFF_SOLDIER_POS,me,12)){end_rocket(i,"lost position");continue;}\n'
    before(3048,"""
                float obstacle[3];
                if(dist<11 || (ray_hit(eye,aim,obstacle,NULL)>0 && bp_metres(obstacle,aim)>4.f)
                    || !bp_rocket_clear(i,eye,aim,yaw,pitch)){
                    end_rocket(i,"unsafe shot");continue;
                }
""")
    before(3056,"        if(bp_since_hit(i)<110 || d->enemy || H->frame<d->reloadUntil)continue;")
    before(3061,"        float rank=1e9f;")
    lines[3068-1]="                if(dd>=HELI_ROCKET_RANGE)continue;\n"
    lines[3069-1]="""
            } else if(dd>=ROCKET_RANGE)continue;
            int kind=vehicle_kind(veh);
            float score=dd*((kind==VK_TANK || kind==VK_IFV || kind==VK_AA)?.68f:1.f);
            if(dd<11 || score>=rank)continue;
"""
    before(3072,"            rank=score;")
    before(4134,"static void bp_spot_confirmed(char *,char *,char *,char *);")
    before(4146,"    bp_spot_confirmed(spotter,target,ent,comp);")
    lines[5597-1]=lines[5597-1].replace("g_fightStart[MAX_BOTS], ","")
    # Single-player diagnostics only. Use actual roster membership, not
    # name/kit heuristics. Avoid player identifiers in this telemetry.
    before(4165,"""
static char *bp_hit_body[MAX_BOTS];
static void bpc_damage(int,char *,float);
static void bpc_tick(void);
static void bpc_reset(void);
""")
    before(4170,"    if(attacker && dmg>0 && dmg<1000)bpc_damage(bot_index(attacker),victimSoldier,dmg);")
    before(4174,"""
        if(attacker && attacker!=H->bots[i]){
            int side=player_team(attacker);
            bp_hit_body[i]=NULL;
            if(dmg>0 && dmg<1000 && (side==1 || side==2) &&
               player_team(H->bots[i])==3-side && bot_index(attacker)<0){
                bp_hit_body[i]=victimSoldier;
                bot_log("policy: player hit bot=%d",i);
            }
        }
""")
    before(4186,"""
            if(bp_hit_body[i]==lastSo[i] && g_dmgBy[i] && H->frame-g_dmgAt[i]<300)
                bot_log("policy: player last_hit bot=%d",i);
            bp_hit_body[i]=NULL;
""")
    before(4238,lines[4310-1]+"""
static int bp_open_bearing(int,char *,float,int,float *);
static unsigned g_fightStart[MAX_BOTS];
#include "response_host.inc"
#include "gear_host.inc"
""")
    lines[4310-1]=""
    before(4241,"    bp_sample_steps();")
    before(4246,"""
        BPReact *bp=bp_react+i;
        if(bp->body!=so || player_vehicle(pl)){
            bp_release_cover(i);*bp=(BPReact){.body=so};
            g_lastHp[i]=0;g_hitAt[i]=0;bp_threat[i]=NULL;
            if(g_nadeAt[i])bp_cancel_throw(i);
            g_nadeLife[i]=0;bp_throw_after[i]=0;
        }
""")
    before(4253,"""
        if(hp>0)bp_cover_tick(i,me,hp,hit,onPanel);
        if(bp->stage || g_reviving[i])continue;
        if(!onPanel)bp_listen(i,me,so);
        if(g_nadeAt[i]||g_rocketVeh[i]||g_gliding[i]||g_boardUntil[i])continue;
""")
    before(4262,"""
                float yaw;
                if(dd>3 && (!safe_read(so+OFF_SOLDIER_YAW,&yaw,4) ||
                    (ep[0]-me[0])*sinf(yaw)+(ep[2]-me[2])*cosf(yaw)<.5f*dd))continue;
                if(g_placeAt[i] || g_giveOn[i]){
                    g_inject[i].hash[0]=IN_PRIMARY;g_inject[i].val[0]=1;g_inject[i].n=1;d->swapAt=H->frame;
                    d->nact=0;
                }
""")
    for n in range(4271,4303):lines[n-1]=""
    for n in range(4322,4326):lines[n-1]=""
    before(4326,"            bp_finish_throw(i,so,me);")
    before(4337,"        if(g_placeAt[i]||g_reviving[i]||bp_since_hit(i)<105 || bp_group_throw(i,so,me))continue;")
    for n in range(4355,4362):lines[n-1]=""
    before(4362,"            if(!launcher && sp<=3 && bp_start_throw(i,me,vp,0))break;")
    before(4817,'#include "player_squads.inc"')
    before(4826,'        if(bp_player_squads(team,pl,n,human,&moves))continue;')
    lines[4881-1] = """
    int attackers=bp_attack_count(ns,na);
    int centre=-1;
    if(!nd && na>2){
        float cx=0,cz=0,best=1e9f;
        for(int a=0;a<na;a++)if(flag_pos(att[a],fp)){cx+=fp[0]/na;cz+=fp[2]/na;}
        for(int a=0;a<na;a++)if(flag_pos(att[a],fp)){
            float radius=hypotf(fp[0]-cx,fp[2]-cz);
            if(radius<best){best=radius;centre=a;}
        }
    }
    for(int order=0;order<attackers;order++){
        int a=bp_lane(order,na,nd,centre);
"""
    lines[4883-1]="        {\n"
    # Use objective ownership for the defensive front, not enemy coordinates.
    lines[4869-1]="""
        for(int k=0;k<g_flagN;k++){
            float p[3];
            if(!flag_pos(k,p) || !flag_ours(k,3-team))continue;
            enemy[0]+=p[0];enemy[2]+=p[2];ne++;
        }
        if(!ne){enemy[0]=teamCen[0];enemy[2]=teamCen[2];}
"""
    lines[4870-1]=""
    lines[4907-1]="""
    static unsigned checked[3];
    if((H->frame%15==0 && checked[team]!=H->frame) || !g_allocAt[team]){
        checked[team]=H->frame;
"""
    before(5446,'#define BP_ADVISOR 1\n#include "squad_host.inc"\n#include "strategy.inc"\n#include "movement_host.inc"\n#include "mobility.inc"')
    before(6874,"    if(!(H->frame%15))bp_advisor_tick();")
    before(6876,"    if(!(H->frame%15))bp_submit();")
    before(6852,"#ifdef BP_JOBS\n    bpn_pump();\n#endif")
    before(6883,"#ifndef BP_JOBS\n#define bpn_stop() ((void)0)\n#endif")
    lines[6883-1]=lines[6883-1].replace("hw_off();","bpn_stop(); bp_disconnect(); hw_off();")
    before(5448,"    if(g_brain)bp_mark_sample();")
    before(5449,"    boat_maps();bp_team_update();bp_travel_sample();")
    before(5461,"        if(bp_team_move(i,pos))continue;")
    before(5461,"        if(bp_shift(i,pos))continue;")
    before(2896,"""
static int bp_falling_clear(const float *p){
    float a[]={p[0],p[1]-.25f,p[2]},b[]={p[0],p[1]-80.f,p[2]},floor[3];
    return sane_pos(p) && rd64(EXE(RVA_RAYCASTER)) && ray_hit(a,b,floor,NULL)>0 &&
        sane_pos(floor) && p[1]-floor[1]>9.f;
}
""")
    before(2904,"""
        static float top[MAX_BOTS];
        static unsigned falling[MAX_BOTS];
        if(g_fallSoldier[i]!=so){
            g_gliding[i]=g_chuteOpen[i]=g_fallLanded[i]=0;
            g_fallPressAt[i]=0;top[i]=me[1];falling[i]=0;
        }
""")
    lines[2908-1]="""
        if(g_fallVy[i]>=-1.f || vy< -70.f){top[i]=me[1];falling[i]=0;}
        else falling[i]++;
        int early=!g_gliding[i] && falling[i]>=16 && vy< -7.f && g_fallVy[i]< -10.5f && top[i]-me[1]>4.5f &&
            !g_inject[i].n && !g_reviving[i] && !g_giveOn[i] && !g_placeAt[i] &&
            bp_falling_clear(me);
        if(!g_gliding[i] && (early || g_fallVy[i]< -FALL_CHUTE_SPEED)){
            bot_log("lanes: descent b=%d early=%d",i,early);
"""
    lines[2918-1]=lines[2918-1].replace("g_fallVy[i] < -FALL_CHUTE_SPEED","(early || g_fallVy[i] < -FALL_CHUTE_SPEED)")
    before(2926,'            bot_log("lanes: landed b=%d elapsed=%u",i,H->frame-g_fallPressAt[i]);')
    # Keep the host jump bindings and retry only on continuing fast falls.
    before(5459,"        if(d->mode==3)g_driveTy[i]=NAN;")
    lines[5489-1]="""
                g_driveTy[i]=g_secPos[i][1];
                int marksman=(BOT_CLASS(i)&3)==3;
                int high=(marksman || (defend && (i/2)%5==2 && !bp_team[i].medic)) && !is_pilot_bot(i) && t<16;
                if(!high)g_perchK[i]=-1;
                if(high){
"""
    lines[4983-1]=lines[4983-1].replace("4.0f","2.7f")
    # Leave capacity for walkable balconies instead of filling all slots
    # with roofs on isolated islands.
    before(4976,"    int approach=g_twoLab?nav_node_label(g_nav,g_twoLab,fp[0],fp[1],fp[2]):0;")
    before(4984,"    if(approach>0 && nav_node_label(g_nav,g_twoLab,p[0],p[1],p[2])!=approach)continue;")
    before(4992,"static int bp_perch_ok(int,int,int,const float *);")
    before(4996,"    char *body=player_soldier(H->bots[i]);float p0[3];if(!body || !safe_read(body+OFF_SOLDIER_POS,p0,12))return -1;")
    before(4998,"        if(!bp_perch_ok(i,k,f,p0))continue;")
    lines[5481-1]=lines[5481-1].replace("defend && g_hold[i]", "g_hold[i] && !d->enemy")
    before(5490,"""                    static unsigned checkAt[MAX_BOTS];
                    if(g_perchFlag[i]!=t || g_perchK[i]>=0 || H->frame>=checkAt[i]){
                    checkAt[i]=H->frame+240;""")
    before(5492,"                    }")
    before(5501,"""
                if(g_perchK[i]>=0 && g_perchFlag[i]==t){
                    float *pt=g_perch[t][g_perchK[i]];
                    tx=pt[0];tz=pt[2];g_driveTy[i]=pt[1];
                    if(fabsf(pos[1]-pt[1])>1.8f)g_hold[i]=0;
                }
""")
    before(5504,"""                if(isfinite(g_driveTy[i]) && fabsf(pos[1]-g_driveTy[i])>1.8f)there=0;
                if(!there && g_hold[i]){
                    g_hold[i]=0;
                    if(!d->enemy && g_aimPtOn[i]==1)g_aimPtOn[i]=d->aimOn=0;
                }""")
    before(5505,'                if(there && high && g_perchK[i]>=0 && (H->frame/15+i)%40==0)bot_log("lanes: high b=%d flag=%d rise=%.1f",i,t,g_driveTy[i]-fp[1]);')
    before(5509,"                    bp_guard_lane(i,so,d,pos);")
    before(851,"    if(d->mode==3 && isfinite(g_driveTy[i]) && fabsf(g_driveTy[i]-pos[1])>1.8f)stop=0;")
    # The no-target branch holds RELOAD until its deadline, but never
    # releases it. An expired input blocks steering and support indefinitely.
    before(5643,"""        if(!d->manual && d->nact==1 && d->act[0]==ACT_RELOAD &&
           H->frame>=d->reloadUntil)d->nact=0;
        if(g_inCover[i] || g_nadeAt[i] || g_placeAt[i] || g_rocketVeh[i])continue;""")
    lines[5649-1]="        if ((H->frame + i) % (d->enemy ? 15 : 10) == 0) {\n"
    before(5649,"        int bp_priority=0;")
    before(5649,"""        if(!d->enemy && (H->frame+i)%3==0){
            float camera_y,camera_p;
            if(safe_read(so+OFF_SOLDIER_YAW,&camera_y,4) && safe_read(so+OFF_SOLDIER_PITCH,&camera_p,4))
                bpg_observe(bp_gaze+i,so,H->frame,camera_y,camera_p);
        }""")
    before(5655,"""#if defined(BF_FIELD) && defined(BP_ADVISOR)
            BPFlank focus=toFlag && !d->manual && !d->enemy && !g_hunt[i][0]?
                bp_flank_window(i,me):(BPFlank){0};
#endif""")
    lines[5666-1]="""
                int bp_ret=bp_returning(i,so,pl[k],bp_now);
                if(!bp_ret && (dd>=bd || bp_priority))continue;
#ifdef BP_ADVISOR
    #ifdef BF_FIELD
                if(!bp_ret && !hunted && focus.drive && bp_peripheral(focus,dx,dz))continue;
    #endif
                if(!bp_ret && !hunted && bp_raid_pass(i,pl[k],dd,dx,dz,me))continue;
#endif
"""
    lines[5670-1]=lines[5670-1].replace("toFlag &&","!bp_ret && toFlag &&")
    lines[5674-1]=lines[5674-1].replace("if (H->frame","if (!bp_ret && H->frame")
    before(5679,"                bp_priority=bp_ret;")
    before(5643, """
        if (so != g_fightSoldier[i] || !so || !d->enemy) bp_reset(&bp_bots[i]);
        if (so != bp_owner[i]) bp_threat[i] = NULL;
        if (d->enemy && d->nact == 1 && d->act[0] == ACT_FIRE && !d->manual)
            d->nact = 0;
""")
    before(5647, """
        const uint32_t bp_now = GetTickCount();
        const unsigned bp_person = (unsigned)i + 1u;
        const BPGun *bp_g=bp_carried(i,H->bots[i],so,d->pistol);
        const BPKit bp_kit = bp_g ? bp_g->style : d->pistol ? BP_PISTOL :
            (is_pilot_bot(i) ? BP_CARBINE : (BPKit)(BOT_CLASS(i) & 3));
""")
    # The host still prioritizes its objective and intervenes at close range.
    # The hard ceiling is the widest allowed return-fire distance, then
    # individual awareness and the real per-kit limit narrow the search.
    lines[5652-1] = "            char *best = NULL; float bd = (bp_g?bp_g->back:bp_range[bp_kit].retaliate) + .01f, yawMe = 0;\n"
    lines[5651-1] = ""
    lines[5669-1] = """
                    BPView view = {bp_now, bp_person, (uintptr_t)es, bp_kit, dd, c,
                        bp_returning(i, so, pl[k], bp_now), 0, 0, bp_g};
                    if (!bp_candidate(&view)) continue;
"""
    # Recheck old targets and the host's alternate close-threat and hit paths.
    # Drop an invalid target before issuing movement or aiming commands.
    before(5712, r"""
        char *bp_es = player_soldier(d->enemy);
        float bp_ep[3], bp_yaw;
        if (!bp_es || !safe_read(bp_es + OFF_SOLDIER_POS, bp_ep, 12) ||
            !safe_read(so + OFF_SOLDIER_YAW, &bp_yaw, 4) ||
            player_team(d->enemy) != 3 - player_team(H->bots[i])) {
            bp_reset(&bp_bots[i]);
            d->enemy = NULL; d->aimOn = 0; d->nact = 0; d->aimAt[0] = 0;
            continue;
        }
        float bp_x = bp_ep[0]-me[0], bp_y = bp_ep[1]-me[1], bp_z = bp_ep[2]-me[2];
        float bp_h = sqrtf(bp_x*bp_x + bp_z*bp_z);
        float bp_dist = sqrtf(bp_h*bp_h + bp_y*bp_y);
        float bp_cos = bp_h > .1f ? (bp_x*sinf(bp_yaw)+bp_z*cosf(bp_yaw))/bp_h : 1;
        BPView current = {bp_now, bp_person, (uintptr_t)bp_es, bp_kit, bp_dist, bp_cos,
            bp_returning(i, so, d->enemy, bp_now), 0, 0, bp_g};
        float bp_chest[3] = {bp_ep[0], bp_ep[1]+1.2f, bp_ep[2]};
#ifdef BF_FIELD
        eye[1]=me[1]+bf_eye_height(so);
        int candidate=bp_candidate(&current);
        int torso=candidate && bpz_clear(eye,bp_ep,bf_target_height(bp_es));
        current.visible=torso || (candidate && bpz_clear(eye,bp_ep,bf_eye_height(bp_es)));
#else
        current.visible = bp_candidate(&current) && can_see(eye, bp_chest, bp_dist);
#endif
        if (!current.visible) {
            bp_reset(&bp_bots[i]);
            d->enemy = NULL; d->aimOn = 0; d->nact = 0; d->aimAt[0] = 0;
            continue;
        }
""")
    before(5629,'#if defined(BP_ADVISOR) && defined(BF_FIELD)\n#include "contact_host.inc"\n#include "cadence_host.inc"\n#include "crossing.inc"\n#include "hit_zone_host.inc"\n#endif')
    before(5748,"#ifdef BF_FIELD\n        bpc_ammo(i,so,bp_g,haveAmmo?mag:-1);\n#endif")
    lines[5685-1]="#if !defined(BP_ADVISOR) || !defined(BF_FIELD)\n"+lines[5685-1]+"#endif\n"
    before(5713,"#if !defined(BP_ADVISOR) || !defined(BF_FIELD)\n        if((H->frame+i)%10==0)bp_report(i,bp_ep);\n#endif")
    before(5721, """
            if(bp_team[i].front && ed>7 && ed<45 && H->frame>=d->reloadUntil &&
                !d->manual && !current.recent_attacker && !g_prone[i]){
                d->fwd=ed>13?.95f:.72f;
                d->strafe=((H->frame/65+i)&1)?.36f:-.36f;
                  if(ed>24 && current.facing>.9f && !bp_bots[i].started && d->mode==3 &&
                     (!bp_bots[i].target || bp_now-bp_bots[i].first<95)){
                    d->fwd=1.f;d->sprint=1;
                }
            }
""")
    before(5768,"        if(d->nact || d->fwd<.95f)d->sprint=0;")
    # Preserve host ammo, switching and reload logic. Avoid two independent
    # reads of a moving target in the same tick.
    lines[5739-1:5741] = [
        "        float *ep = bp_ep, yaw = bp_yaw, pitch;\n",
        "        if (!safe_read(so + OFF_SOLDIER_PITCH, &pitch, 4) || !isfinite(pitch+yaw)) { d->nact = 0; continue; }\n",
        ""
    ]
    lines[5742-1:5745]=["""
        float dx=bp_x,dz=bp_z,ye=wrap_pi(atan2f(dx,dz)-yaw);
#ifdef BP_ADVISOR
        bp_hand[i].footwork=bp_footwork(i,d,so,bp_es,me,dx,dz,&current);
#endif
        int pose=(int)rd32(bp_es+OFF_SOLDIER_POSE);
        float height=pose==2?.35f:pose==1?.85f:1.2f,offset=0;
        float elevation=atan2f(ep[1]+height-eye[1],fmaxf(.1f,bp_h));
        bp_follow3(&bp_hand[i],&current,me[0],me[1],me[2],ep[0],ep[1],ep[2],
                   yaw,ye,pitch,elevation-pitch);
#ifdef BF_FIELD
        if(bpg_trial)bpt_review(i,so,bp_es,ep,bp_dist,bp_now);
#endif
        bp_first_pull(&bp_hand[i],&bp_bots[i],&current,ye);
        int bp_moving=0;
#if defined(BP_ADVISOR) && defined(BF_FIELD)
        bp_moving=bp_opening(i,d,so,bp_es,me,ep,eye,yaw,&current);
#endif
#ifdef BF_FIELD
        bp_approach(&bp_hand[i],&current,0);
#else
        if(bp_approach(&bp_hand[i],&current,!bp_moving && !d->manual && !g_reviving[i] &&
                H->frame>=d->reloadUntil && !g_prone[i] && H->frame>=d->jumpUntil && !g_inCover[i])) {
            d->jumpStart=H->frame; d->jumpUntil=H->frame+5;
            bot_log("policy: jump bot=%d distance=%.1f",i,bp_dist);
        }
        if(!bp_moving && bp_hand[i].charging && bp_dist>3 && !d->manual){
            d->fwd=.85f;d->strafe=(i&1)?.35f:-.35f;
        }
#endif
#ifdef BF_FIELD
        float point=bpz_height(i,&current,eye,ep,bp_es,torso,pose);
        offset=point-height;height=point;
#endif
        bp_aim[i]=bp_sight(&bp_hand[i],dx,bp_y+offset+1.6f-(eye[1]-me[1]),dz,pose,BULLET_SPEED,BULLET_GRAVITY,
                           H->frame,(uintptr_t)d->enemy);
        int burst_style=bp_style(&current);
#ifdef BF_FIELD
        BPState *series=bp_bots+i;
        if(burst_style!=BP_TAP){
            if(!series->style || (series->started && series->style_phase!=series->phase &&
                                  current.now-series->phase>=series->on+series->rest)){
                float u[10];bpe_values(bp_open[i].view,u);
                series->style=bpe_fire(u,(bp_draw(&current,series->first+series->phase+113u)>>8)/16777216.f);
                series->style_phase=series->phase;
            }
            burst_style=series->style;
        }
#endif
        float base_yaw=bp_aim[i].yaw,base_pitch=bp_aim[i].pitch;
        bp_walk_burst(burst_style,bp_aim+i,bp_bots+i,&current,bp_hand+i);
        bpg_observe(bp_gaze+i,so,H->frame,yaw,pitch);
        bpg_project(bp_gaze+i,bp_aim+i,&current,atan2f(dx,dz),
                    atan2f(bp_y+height-(eye[1]-me[1]),fmaxf(.1f,bp_h)));
        int onTarget=bp_trigger_ready(burst_style,bp_angle(bp_aim[i].yaw-yaw),
            bp_aim[i].pitch-pitch,bp_dist,bp_gaze[i].speed,current.recent_attacker);
        if(bp_gaze[i].flick==1 && bp_gaze[i].speed>=6 &&
           (!bp_bots[i].started || bp_bots[i].target!=current.target))onTarget=0;
""","","",""]
    lines[5765-1:5767] = ["""
        current.aligned = onTarget && !bp_moving;
        int first_burst = !bp_bots[i].started || bp_bots[i].target != current.target;
        d->nact = bp_tick(&bp_bots[i], &current) == BP_FIRE;
#ifdef BF_FIELD
        if(d->nact && !bf_barrel(eye,yaw,pitch,bp_h))d->nact=0;
        if(bpg_trial && (fabsf(bp_y)>=1 || fabsf(bp_hand[i].vy)>=1) &&
           ((H->frame+i)%15==0 || (d->nact && first_burst)))
            bot_log("pitch: track b=%d frame=%u dy=%.2f planar=%.2f aim=%.4f actual=%.4f rate=%.3f lead=%.3f fire=%d",
                    i,H->frame,bp_y,bp_h,bp_aim[i].pitch,pitch,bp_gaze[i].vy,bp_hand[i].lead_y,d->nact!=0);
        if(bpg_trial && d->nact && first_burst)
            bot_log("zone: intent b=%d high=%d torso=%d range=%.1f",i,series->aimHigh,torso,bp_dist);
        if(d->nact && (first_burst || bpc_cycles[i].phase!=bp_bots[i].phase))
            bpc_begin(i,&current,bp_es,pose,hypotf(bp_angle(base_yaw-yaw),base_pitch-pitch));
        if(bpg_trial && d->nact && first_burst)
            bot_log("burst: style=%d range=%.2f residual=%.5f offset=%.5f hold=%u",
                burst_style,bp_dist,hypotf(bp_angle(base_yaw-yaw),base_pitch-pitch),
                hypotf(bp_angle(bp_aim[i].yaw-yaw),bp_aim[i].pitch-pitch),bp_bots[i].on);
#endif
        bp_control(&bp_hand[i],&current,&bp_bots[i]);
        if (d->nact && first_burst){
              int opponent=bot_index(d->enemy);
              bot_log("policy: trigger bot=%d kit=%d model=%s range=%.1f return=%d error=%d delay_ms=%u gate_ms=%u vs_player=%d opponent=%d",
                    i, (int)bp_kit, bp_g?bp_g->key:"fallback", bp_dist, current.recent_attacker,bp_hand[i].missed || fabsf(bp_hand[i].flick)>.3f,
                      (unsigned)(bp_now - bp_bots[i].first),(unsigned)bp_bots[i].delay,opponent<0,opponent);
        }
""", "", ""]
    from field_adapter import integrate
    integrate(lines, before)
    return "".join(lines)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("src", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    result = render(args.src / "core.c")
    args.output.mkdir(parents=True, exist_ok=False)
    shutil.copyfile(Path(__file__).with_name("shot_check.inc"),args.output/"shot_check.inc")
    for file in ("nav.c", "chat.c", "nav.h", "chat.h", "host.h"):
        shutil.copyfile(args.src / file, args.output / file)
    # Preserve legacy ! commands. Pass the source channel as metadata and
    # accept @ mentions without forwarding arbitrary chat to the game logic.
    bridge=args.output/"chat.c"
    src=bridge.read_text(encoding="utf-8")
    edits=[
        ("w[2][0] == '!'", "(w[2][0] == '!' || w[2][0] == '@')"),
        ('sizeof g_in[g_inHead].text, "%s", w[2]', r'sizeof g_in[g_inHead].text, "%s%s", nw>3 && !strcmp(w[3],"team")?(nw>4 && !strcmp(w[4],"1")?"\003":nw>4 && !strcmp(w[4],"2")?"\004":"\002"):"", w[2]'),
        ('            request(n, words);','''            if(n>=4 && !strcmp(words[0],"admin.say") &&
               (!strcmp(words[2],"team") || !strcmp(words[2],"squad"))){
                char answer[2048],*parts[12];
                int got=rcon_call(n,words,parts,12,answer,sizeof answer);
                if(g_log)g_log("radio: channel=%s result=%s",words[2],got>0?parts[0]:"timeout");
            }else request(n,words);''')]
    for old,new in edits:
        if src.count(old)!=1:
            raise SystemExit("Unsupported chat.c bridge")
        src=src.replace(old,new)
    bridge.write_bytes(src.encode("utf-8"))
    nav_path=args.output/"nav.c"
    nav=nav_path.read_text(encoding="utf8")
    build=nav.index("unsigned char *nav_boat_mask(")
    finish=nav.index("    return m;",build)
    query=nav.index("int nav_landings(",finish)
    scan="    for (int node = 0; node < n; node++) {"
    start=nav.index(scan,query)
    if not nav[start+len(scan):].lstrip().startswith("if (mask[node] != 3)"):
        raise SystemExit("Unsupported nav.c beach scan")
    nav=(nav[:build]+'#include "shore.h"\n'+nav[build:finish]+
         "    bp_shore_build(g,m,n);\n"+nav[finish:start]+
         """    int indexed=bp_shore_ready(g,mask,n);
    int end=indexed?bp_shore.count:n;
    for(int idx=0;idx<end;idx++){
        int node=indexed?bp_shore.nodes[idx]:idx;"""+nav[start+len(scan):])
    # Reject impossible first legs before costly physics calls. The host
    # entry point retains all candidates, including for vehicles and boats.
    first=nav.index("int nav_smooth_path(")
    end=nav.index(")\n{",first)
    signature=nav[first:end].replace("nav_smooth_path","bp_nav_smooth")+", unsigned long long first)"
    wrapper=nav[first:end]+"""){
    return bp_nav_smooth(g,ray,sx,sy,sz,nodes,len,out,maxPts,~0ULL);
}
"""
    guard="                    if (anchor >= 0 && !straight_walkable"
    if nav.count(guard)!=1:raise SystemExit("Unsupported nav.c path smoother")
    nav=nav[:first]+signature+";\n"+wrapper+signature+nav[end+1:]
    nav=nav.replace(guard,"                    if (anchor < 0 && j < 64 && !(first & (1ULL << j))) continue;\n"+guard)
    nav_path.write_bytes((nav+"\nint bp_nav_previous_limit(void){return s_maxExpanded;}\n").encode("utf8"))
    shutil.copyfile(ROOT/"shore.h",args.output/"shore.h")
    for file in ("advice_policy.h","deployable.h","deployable.inc","close_arms.h","close_arms.inc","close_weights.h",
                 "path_pool.inc","path_tactics.inc","path_search.h","path_graph.h","passage_weights.h",
                 "siege.h","siege.inc","guerrilla.inc","relay.inc","relay_weights.h","siege_roles.h","siege_weights.h","screen_risk.h","smoke.h","smoke.inc","countergear.h","countergear.inc",
                 "placement.h","beacon.inc","egress.h","metro_gates.h","egress_corner.inc","egress.inc","pass_trace.h",
                 "wall_pass.inc","wall_pass_host.inc","lip.h","lip.inc",
                 "terrain.h","terrain_weights.h","approach.h","approach.inc","openings.inc","lane_policy.h","lane_learning.inc",
                 "pursuit.h","pursuit.inc","pursuit_weights.h",
                 "gap.h","gap_scan.h","gap.inc","gap_weights.h","formation_weights.h","field_returns.h"):
        shutil.copyfile(ROOT/file,args.output/file)
    for file in ("engagement.h","balance.h","advisor_host.inc","movement_host.inc","weapons.h","handling.h","medic.h","medic_host.inc","gun_host.inc","response.h","response_host.inc","march.inc","gear_host.inc","squad_host.inc","map_host.inc","objective_host.inc","tempo.h","deploy_host.inc"):
        shutil.copyfile(ROOT/file,args.output/file)
    shutil.copyfile(ROOT/"layer.h",args.output/"layer.h")
    shutil.copyfile(ROOT/"recall_weights.h",args.output/"recall_weights.h")
    for file in ("arena.h","arena_routes.h","arena_host.inc","arena_roles.inc","spatial.inc","bearing.h","mobility.inc","field.h","timing_weights.h","intel.inc","ordnance.inc","teamplay.inc","relief.inc","recovery.inc","stock.inc",
                 "pace.h","pace_weights.h","sequence.inc","route_model.h","formation.inc","formation.h","wall.inc","navigation_weights.h",
                 "gaze.h","gaze_policy.h","gaze_weights.h","burst.h","cadence.h","cadence_weights.h","cadence_host.inc",
                 "zoom.h","zoom_host.inc",
                 "exposure.h","exposure_weights.h","exposure_host.inc","crossing.inc",
                 "hit_zone.h","hit_zone_weights.h","hit_zone_host.inc",
                 "tracking.h","tracking_weights.h",
                 "coop.h","coop_weights.h","coop.inc","horizon.inc","priority.inc","composition.h","roster.inc",
                 "player_squads.inc","duel.h","duel_weights.h","contact_host.inc",
                 "contact.h","contact_weights.h","strategy.inc","lift.inc","survey.inc","route_field.h","route_host.inc",
                 "station.inc","combined.inc","flow.h","crew.inc","crew.h",
                 "fleet.h","fleet.inc","fleet_squads.inc","stranded.inc","fleet_radio.inc",
                 "radio.h","radio.inc","radio_host.inc","command.h","command_weights.h",
                 "strength.h","strength.inc","strength_weights.h","stores.h","logistics.inc"):
        shutil.copyfile(ROOT/file,args.output/file)
    (args.output / "core.c").write_bytes(result.encode("utf-8"))
    # Include only the pure combat loop and our state in the mock test.
    state = result.split('#include "engagement.h"\n', 1)[1].split('// ---- Hit reactions', 1)[0]
    tick = result[result.index('static void fight_tick(void)\n{'):]
    tick = tick[:tick.index('\n}\n') + 3]
    (args.output / "tick_only.inc").write_bytes((state + tick).encode("utf-8"))

if __name__ == "__main__":
    main()
