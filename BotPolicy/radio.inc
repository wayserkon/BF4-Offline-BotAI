#include "radio.h"
#include "command.h"
/* Squad leadership is tactical. No changes to BF4 ranks or player permissions. */
typedef struct {char *leader;unsigned last,spoken;int flag;} BRSquad;
typedef struct {char *self,*body,*sender,*source;unsigned until;int side,sq,rank,flag,fromSq;float goal[3];} BRMove;
static BRSquad br_squads[3][33];
static BRMove br_moves[MAX_BOTS];
static unsigned br_team_msg[3],br_voice[3],br_next[3],br_human[3];
static char *br_first[3];
static int br_home[3];
/* Metro's capture entities are interleaved with inactive slots. Identify
   the three live flags by their recorded origins, not enumeration order. */
static int br_label(int k){
    if((unsigned)k>=32)return -1;
#ifdef BF_FIELD
    if(g_nav && !g_navBuilding && !strcmp(g_nav->level,"XP0_Metro_ConquestLarge0")){
        static const float centres[][2]={{-197.793f,-528.641f},{-196.304f,-400.929f},{-184.620f,-283.316f}};
        const float *p=bp_flags[k].pos;
        for(int j=0;j<3;j++)if(hypotf(p[0]-centres[j][0],p[2]-centres[j][1])<6)return j;
        return -1;
    }
#endif
    return k<26?k:-1;
}
static char br_letter(int k){
    int j=br_label(k);return j<0?'?':(char)('A'+j);
}
static int br_flag(int letter){
    int found=-1;
    for(int k=0;k<32 && k<g_flagN;k++)if(bp_flags[k].valid &&
        g_flag[k]==bp_flags[k].identity && br_label(k)==letter){
        if(found>=0)return -1;
        found=k;
    }
    return found;
}
static void br_leaders(void){
    char *players[128];int n=all_players(players,128);
    if(n<0 || n>128)return;
    char *pick[3][33]={{0}};int value[3][33]={{0}},present[3]={0};
    for(int j=0;j<n;j++){
        char *p=players[j];int t=player_team(p),sq=player_squad(p),i=bot_index(p);
        if(t<1 || t>2)continue;
        if(p==br_first[t])present[t]=1;
        if(sq<1 || sq>32)continue;
        if(i<0 && !br_first[t]){br_first[t]=p;br_home[t]=sq;present[t]=1;}
        BRSquad *s=&br_squads[t][sq];
        int score=p==br_first[t] && sq==br_home[t]?100:
            2+(s->leader==p)*3+!!player_soldier(p)*6+(i>=0 && !is_pilot_bot(i))*2;
        if(score>value[t][sq]){pick[t][sq]=p;value[t][sq]=score;}
    }
    for(int t=1;t<=2;t++){
        if(!present[t])br_first[t]=NULL;
        for(int q=1;q<=32;q++)bp_captain[t][q]=br_squads[t][q].leader=pick[t][q];
    }
}
static int br_captain(char *p){
    int side=player_team(p),sq=player_squad(p);
    return side>=1 && side<=2 && sq>0 && sq<=32 && br_squads[side][sq].leader==p;
}
static int br_driver(char *p){
    char *v=player_vehicle(p);
    return v && rd32(p+0x14e0)==0 && vehicle_valid(v) && bp_key_vehicle(v);
}
/* This is the only route to visible AI messages. No global fallback.
   User-supplied chat text is never used as a command or echoed as a reply. */
static void br_message(int team,int sq,int scope,int bot,const char *text,int reply){
    if(team<1 || team>2 || scope==BR_DIRECT || (scope==BR_LOCAL && (sq<1 || sq>32)))return;
    if(bot>=0){
        if(bot>=H->botCount || player_team(H->bots[bot])!=team)return;
        if(scope==BR_LOCAL && player_squad(H->bots[bot])!=sq)return;
        if(scope==BR_SIDE && !br_captain(H->bots[bot]) && !br_driver(H->bots[bot]))return;
    }
    unsigned f=H->frame,*time=scope==BR_SIDE?br_team_msg+team:&br_squads[team][sq].spoken;
    if(*time && f-*time<(reply?65:scope==BR_SIDE?1080:480))return;
    *time=f;
    char line[120];
    if(bot>=0)snprintf(line,sizeof line,"[AI %d] %s",bot,text);
    else snprintf(line,sizeof line,scope==BR_SIDE?"[指挥官] %s":"[小队] %s",text);
    if(scope==BR_SIDE)chat_rcon("admin.say\t%s\tteam\t%d",line,team);
    else chat_rcon("admin.say\t%s\tsquad\t%d\t%d",line,team,sq);
}
static void br_ack(int i,char *caller,int direct){
    if(i<0 || i>=H->botCount || !caller || !player_soldier(H->bots[i]))return;
    int team=player_team(caller),sq=player_squad(caller);
    if(team<1 || team>2 || player_team(H->bots[i])!=team)return;
    if(sq!=player_squad(H->bots[i])){
        if(bot_index(caller)<0 && !direct)br_message(team,sq,BR_LOCAL,-1,"友军已响应。",1);
        return;
    }
    if(H->frame-br_voice[team]>150){
        br_voice[team]=H->frame;bot_say_later(i,ORD_AFFIRMATIVE,30);
    }
    if(bot_index(caller)<0 || direct)br_message(team,sq,BR_LOCAL,i,"收到，正在行动。",1);
}
static int br_free(int i,int side){
    BPTeam *s=bp_team+i;BotDrive *d=DRIVE(i);
    return s->mobile && s->team==side && s->body==player_soldier(H->bots[i]) &&
        player_team(H->bots[i])==side && !player_vehicle(H->bots[i]) && !d->manual &&
        !d->enemy && !g_reviving[i] && !g_gliding[i] && !g_inCover[i] && !g_rocketVeh[i] &&
        !g_giveOn[i] && !g_boardUntil[i] && !g_placeAt[i] && !g_nadeAt[i] && !g_repVeh[i] &&
        !g_inject[i].n && bp_since_hit(i)>90 && soldier_health(s->body)>=42;
}
static int br_plan(char *p,BRCall c){
    int side=player_team(p),sq=player_squad(p),src=bot_index(p);
    if(side<1 || side>2 || sq<1 || sq>32 || !player_soldier(p))return 0;
    int leader=br_captain(p),direct=c.scope==BR_DIRECT,support=c.action==BR_SUPPORT;
    int rank=br_priority(src<0,leader,direct,support);
    if(src<0 && leader)rank+=4;
    c.scope=br_scope(direct,c.scope==BR_SIDE,leader,br_driver(p));
    unsigned f=H->frame;
    float pos[3],target[3];char *v=player_vehicle(p);
    if(v?!vehicle_pos(v,pos):!safe_read(player_soldier(p)+OFF_SOLDIER_POS,pos,12))return 0;
    if(!sane_pos(pos))return 0;
    int k=c.flag;
    if(!support && k<0)k=bp_strategy_goal(side,sq);
    if(k>=0){
        if(k>=32 || k>=g_flagN || !bp_flags[k].valid || bp_flags[k].identity!=g_flag[k])return 0;
        memcpy(target,bp_flags[k].pos,12);
    }else memcpy(target,pos,12);
    int quota=direct?1:c.scope==BR_SIDE?5:leader?4:2,accepted=0,first=-1;
    int assigned[33]={0};
    for(int pass=0;pass<quota;pass++){
        int best=-1;float cost=1e6f,goal[3];
        for(int i=0;i<H->botCount;i++){
            char *pl=H->bots[i];int q=player_squad(pl);
            /* Other squads cannot reassign the human leader's soldiers. */
            if(src>=0 && q!=sq && q>0 && q<=32 && br_first[side] &&
               br_squads[side][q].leader==br_first[side])continue;
            if(i==src || q<1 || q>32 || !br_reaches(side,sq,player_team(pl),q,c.scope,c.target,i) ||
               !br_free(i,side) || (c.scope==BR_SIDE && assigned[q]>=2))continue;
            BRMove *m=br_moves+i;
            if((m->sender==p && m->until>f && m->flag==k && m->body==bp_team[i].body && m->sq==q) ||
               (m->body==bp_team[i].body && m->sq==q && br_keep(m->rank,m->until,rank,f)))continue;
            float *a=bp_team[i].position,d=bp_metres(a,target);
            if(d<6 || (support && d>105) || (!direct && c.scope==BR_SIDE && d>265))continue;
            float score=d+(q==sq?0:13)+(bp_team[i].medic && bp_team[i].partner?16:0);
            if(score>=cost)continue;
            float angle=2.4f*i,r=support?7:5;
            float spot[]={target[0]+r*cosf(angle),target[1],target[2]+r*sinf(angle)},pt[3];
            if(!bp_side_node(a,spot,pt) && !bp_side_node(a,target,pt))continue;
            cost=score;best=i;memcpy(goal,pt,12);
        }
        if(best<0)break;
        int q=player_squad(H->bots[best]);BRMove *m=br_moves+best;
        *m=(BRMove){H->bots[best],bp_team[best].body,p,player_soldier(p),
            f+(support?480:780),side,q,rank,k,sq,{0}};
        memcpy(m->goal,goal,12);assigned[q]++;if(first<0)first=best;accepted++;
    }
    if(accepted){
        bot_log("radio: plan side=%d squad=%d scope=%d sender=%d leader=%d action=%d flag=%d accepted=%d",
            side,sq,c.scope,src,leader,c.action,k,accepted);
        if(src>=0){
            char line[92];
            if(support)snprintf(line,sizeof line,"交火吃紧，请求支援！");
            else if(k>=0)snprintf(line,sizeof line,"一起进攻 %c 点！",br_letter(k));
            else snprintf(line,sizeof line,"一起推进！");
            if(direct && player_squad(H->bots[first])==sq){
                char mention[112];snprintf(mention,sizeof mention,"@%d %s",first,line);
                br_message(side,sq,BR_LOCAL,src,mention,0);
            }else br_message(side,sq,c.scope,src,line,0);
            if(!support && !direct && f-br_voice[side]>240){bot_say(src,ORD_GO_GO_GO);br_voice[side]=f;}
        }else if(!support && k>=0 && !direct && player_squad(H->bots[first])==sq){
            char line[90];snprintf(line,sizeof line,"收到，%d 人向 %c 点推进。",accepted,br_letter(k));
            br_message(side,sq,BR_LOCAL,first,line,1);
        }
        br_ack(first,p,direct);
    }
    return accepted;
}
static int br_move(int i,const float *p){
    BRMove *m=br_moves+i;
    if(!m->until)return 0;
    if(m->until<=H->frame || m->until-H->frame>900 || m->self!=H->bots[i] ||
       m->body!=player_soldier(m->self) || m->side!=player_team(m->self) ||
       m->sq!=player_squad(m->self) || !bf_member(m->sender) ||
       player_team(m->sender)!=m->side || player_squad(m->sender)!=m->fromSq ||
       player_soldier(m->sender)!=m->source ||
       (m->flag>=0 && (m->flag>=g_flagN || flag_ours(m->flag,m->side))) ||
       bp_metres(m->goal,p)<4){m->until=0;return 0;}
    if(!br_free(i,m->side) || DRIVE(i)->nact || g_aimPtOn[i]>1)return 0;
#ifdef BP_ADVISOR
    if(bot_index(m->sender)>=0 && bp_raid_drive(i)>0 && m->flag!=bp_raid_goal(i))return 0;
    if(m->rank<8 && bot_index(m->sender)>=0 && bp_crosses_flank(i,p,m->goal))return 0;
#endif
#ifdef BP_ROUTE_FIELD
    if(m->flag>=0 && bpr_order(i,p,m->flag))return 1;
#endif
    return bp_retask(i,m->goal);
}
