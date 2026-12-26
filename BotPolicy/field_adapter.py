"""Integration points for the pinned upstream source, after v1.4 edits."""

def integrate(lines,before):
    # A partially lost home flag has its own response policy. Do not also
    # turn it into a full-squad offensive order until possession really changes.
    before(4859,"static int bp_guarded(int,int);")
    lines[4876-1]=lines[4876-1].replace("!flag_ours(f, team)", "!flag_ours(f, team) && !bp_guarded(f,team)")
    lines[4910-1]=lines[4910-1].replace("(unsigned)flag_ours(f, team)", "(unsigned)(flag_ours(f, team) || bp_guarded(f,team))")
    # Vehicle dismounts must not keep a 90-second assignment on a safe flag.
    before(5478,"        if(g_localFlag[i] && (g_localFlag[i]>g_flagN || flag_ours(g_localFlag[i]-1,team)))g_localFlag[i]=0;")
    before(5479,"""        if(defend || (t>=0 && flag_ours(t,team))){
                if(bp_sweep(i,t,pos))continue;
                t=-1;
            }""")
    # Infantry uses a world-only query, so the probe can start inside the
    # shooter's capsule. Keep other game modes' vehicle checks unchanged.
    before(5678,"""#ifdef BF_FIELD
                eye[1]=me[1]+bf_eye_height(so);
                chest[1]=ep[1]+bf_target_height(es);
                if(!bf_line_open(eye,chest))continue;
#else""")
    before(5679,"#endif")
    lines[857-1]=lines[857-1].replace("a < 0.6f","a < 0.74f")
    for k in [5486,5504]:
        lines[k-1]=lines[k-1].replace("(20 + rand() % 11)", "(bp_team[i].front ? 5 + rand()%5 : 12 + rand()%9)")
    # Reaching the inside of a corner early cuts into the next wall.
    lines[2004-1]=lines[2004-1].replace("> 2.25f","> 1.69f")
    before(809,"static int bf_exiting(int);")
    # Face and move independently through an escape, including a real backstep
    # when the exit lies behind us. Otherwise the turn itself pushes into the wall.
    before(859,"""
    if(d->mode==3 && !d->manual && bf_exiting(i)){
        float len=hypotf(dx,dz);
        if(len>.05f){
            float forward=(dx*sinf(yaw)+dz*cosf(yaw))/len;
            d->fwd=forward;d->strafe=(dx*cosf(yaw)-dz*sinf(yaw))/len;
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
static void bf_team_drive(int,BotDrive *);
static void bf_coop_tick(void);
""")
    before(809,"static void bf_unstick(int,char *,BotDrive *,const float *,float *,float *);")
    before(830,"    bf_unstick(i,so,d,pos,&wx,&wz);")
    lines[1092-1]=lines[1092-1].replace("float fwd = d->fwd;", """
        bf_team_drive(i,d);
        int bf_fire=bf_pressure(i,d);
        float fwd = d->fwd;""")
    before(1097,"        if(bf_fire && nact<5)acts[nact++]=ACT_FIRE;")
    before(6878,"    bf_coop_tick();")
    before(2559,"""#include "stock.inc"
static void bf_request(int,char *,int);
static int bf_claimed(char *,int);
static char *bf_patient[MAX_BOTS];
static int bf_capacity[MAX_BOTS];
static void bf_new_life(int,char *);
""")
    before(2565,"""        if(bf_patient[i]!=so)ammoAt[i]=healAt[i]=0;
        bf_new_life(i,so);""")
    before(2571,"            bf_request(i,so,ORD_NEED_AMMO);")
    before(2571,"            bf_signal(player_team(pl),2,0);")
    before(2577,"            bf_request(i,so,ORD_NEED_MEDIC);")
    before(2577,"            bf_signal(player_team(pl),0,0);")
    before(3076,"            bf_signal(player_team(H->bots[i]),1,0);")
    before(4349,"            bf_signal(player_team(H->bots[i]),1,0);")
    lines[2554-1]="#define SELF_REQUEST_COOLDOWN (17 * 60)\n"
    lines[2590-1]=lines[2590-1].replace("static void orders_tick(void)", """
#include "relief.inc"
#include "priority.inc"
static void bf_new_life(int i,char *so){
    if(bf_patient[i]!=so){
        bf_patient[i]=so;bf_need[i][0]=bf_need[i][1]=0;bf_capacity[i]=0;
        bf_watch[i][1].until=bf_watch[i][2].until=0;
        bf_recent[i][1]=bf_recent[i][2]=0;
    }
}
static void orders_tick(void)""")
    before(2592,"    bf_priority();")
    # A quick drop lands at the carrier's feet. Walk within pickup range.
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
    lines[1287-1]="""
            if((ok=class_gear_ok(pl,gearRow))){
                if(gearRow!=0 && gearRow!=2)break;
                int box=kit_gadget_action(pl,gearRow==2?"ammobag":"/u_medkit");
                if(box==13 || (tries>=90 && gear_entry(pl,kClassGear[gearRow][0])==13) || tries>=160)break;
                ok=0;
            }
"""
    lines[2646-1]="""
            float reach=bf_safe_cache(b,me,a,c)?9.f:2.65f;
            if(hypotf(a[0]-c[0],a[2]-c[2])>reach)continue;
"""
    before(2590,"static int bf_safe_cache(int,char *,const float *,const float *);")
    before(2647,"            g_aimPtOn[b]=0;g_hold[b]=0;d->strafe=0;")
    before(2593,"        if(bf_priority_order(k))continue;")
    before(2606,"""            int bf_kind=slot==0?2:1;
            if(bf_claimed(g_ord[k].from,bf_kind))break;
            int needer=bot_index(g_ord[k].from);
            if(needer>=0 && needer<H->botCount && bf_recent[needer][bf_kind]>H->frame)break;
            if(act && !bf_giver(b))act=0;""")
    lines[2609-1]="                float fp[3], bd=1e8f;\n"
    lines[2616-1]="                        if(!bf_giver(q) || !(qa=gear_entry(H->bots[q],kClassGear[slot][0])))continue;\n"
    before(2618,"""
                        int requester=bot_index(g_ord[k].from);
                        if(requester>=0 && !bf_call_safe(sqrtf(dd),fp[1]-qp[1],
                             g_hitAt[q]?H->frame-g_hitAt[q]:0xffffffffu,0))continue;
                        if(requester<0 && (dd>3600 || fabsf(fp[1]-qp[1])>4))continue;
                        if(player_squad(g_ord[k].from)>0 && player_squad(H->bots[q])==player_squad(g_ord[k].from))dd*=.77f;
                        if(bf_style(q,player_team(H->bots[q]))==BF_TEAM)dd*=.75f;
""")
    before(2622,"""
            if(!player_soldier(g_ord[k].from))break;
            bf_jobs[g]=(BFJob){g_ord[k].from,player_soldier(g_ord[k].from),player_soldier(H->bots[g]),
                               bf_kind,H->frame,H->frame,1e6f};
""")
    before(2641,"""
        int status=bf_continue(b);
        if(status!=1){
            bot_log("field: cancelled b=%d result=%d age=%u",b,status,H->frame-bf_jobs[b].since);
            bf_end_give(b);continue;
        }""")
    lines[2654-1]=lines[2654-1].replace("t == 36","t == 9")
    lines[2655-1]=lines[2655-1].replace("t == 60","t == 23")
    before(2655,"""
        if(t==23){
            bf_priority_done(b);
            int j=bot_index(bf_jobs[b].client);
            bf_observe(j,bf_jobs[b].kind);bf_drop[b]=H->frame+335;
            bot_log("field: delivery b=%d recipient=%d kind=%d",b,j,bf_jobs[b].kind);
        }
""")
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
    before(5461,"        if(bf_rendezvous(i,pos))continue;")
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
#endif""")
    before(1093,"""#ifdef BF_ARENA
        v2_drive(i,d);fwd=d->fwd;
#endif""")
    before(5629,"""#ifdef BF_ARENA
#include "arena_host.inc"
#endif""")
    before(6873,"    bf_offer();")
    before(4238,'#include "ordnance.inc"')
    before(4318,"    bf_verify_use(i,so);if(so && so!=g_nadeSoldier[i])bf_inventory(i,pl);")
    before(4337,"        if(!g_placeAt[i] && !g_reviving[i] && bp_since_hit(i)>=105 && bf_throw_plan(i,me))continue;")
    before(5446,'#include "recovery.inc"')
    before(5629,'#include "teamplay.inc"\n#include "intel.inc"')
    before(5679,"""#ifdef BF_FIELD
                if(bf_smoked(eye,chest))continue;
#endif""")
    before(5713,"""#ifdef BF_FIELD
        bf_note(i,so,player_team(H->bots[i]),bp_ep,H->frame,BF_EYE);
#endif""")
    before(2798,"        if(!best->player || best->medic || best->released || best->removed)continue;")
    lines[2788-1]=lines[2788-1].replace("H->frame % 15 != (unsigned)i % 15","H->frame % 10 != (unsigned)i % 10")
    before(2757,"""            if(!g_revStep[i] && dist>1.f && dist<=3.25f && fabsf(me[1]-e->pos[1])>=.85f){
                end_revive(i,"different floor");bp_hold_off[i]=H->frame+120;continue;
            }""")
