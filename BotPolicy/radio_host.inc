/* Only fixed commands reach the dispatcher. A failed @ lookup never
   becomes a squad broadcast, a cross-team instruction or an admin command. */
static int br_match(const char **cursor,int side){
    const char *p=*cursor;int found=-1;size_t size=0;
    for(int j=0;j<H->botCount;j++){
        if(player_team(H->bots[j])!=side)continue;
        char name[64],number[12];player_name(H->bots[j],name,sizeof name);
        snprintf(number,sizeof number,"%d",j);
        const char *parts[]={number,name,!strncmp(name,"[BOT] ",6)?name+6:name};
        for(int k=0;k<3;k++){
            size_t n=strlen(parts[k]);
            if(!n || n<size || !br_word(p,parts[k]))continue;
            if(n==size && found!=j)found=-2;else found=j;
            size=n;
        }
    }
    *cursor=br_spaces(p+size);return found;
}
static void br_cancel(char *p,int target){
    for(int i=0;i<H->botCount;i++){
        if(target>=0 && target!=i)continue;
        if(br_moves[i].sender==p)br_moves[i].until=0;
        if(g_rideFor[i]==p)g_rideFor[i]=NULL;
        if(g_giveOn[i] && bf_jobs[i].client==p)bf_end_give(i);
    }
    for(int k=1;k<=2;k++)if(bf_ticket[k].client==p &&
       (target<0 || bf_ticket[k].last==target))bf_ticket[k]=(BFTicket){0};
}
/* Only the server's team channel plus a fresh role and matching sender
   can originate a strategic order. A commander need not have a soldier. */
static int br_directive(const char *who,const char *text,int t){
    if(!bp_occupied(t) || !bp_holder[t] || bp_holder[t]!=bp_call_sign(who))return 0;
    BRCall c={.scope=BR_SIDE,.target=-1};
    if(!br_parse(text,&c))return 0;
    if(c.action==ORD_NEGATIVE){
        bp_directive[t]=(BPDirective){0};
        br_message(t,0,BR_SIDE,-1,"已取消队伍指令。",1);return 1;
    }
    if(c.action!=ORD_GO_GO_GO && c.action!=BR_DEFEND)return 0;
    int k=c.flag<0?-1:br_flag(c.flag),defend=c.action==BR_DEFEND;
    if(k<0 || !!(flag_ours(k,t) || bp_guarded(k,t))!=defend){
        br_message(t,0,BR_SIDE,-1,"请指定可攻占的目标或需要回防的己方据点。",1);return 1;
    }
    bp_directive[t]=(BPDirective){bp_holder[t],H->frame+1800,bp_flags[k].identity,k,defend};
    char line[96];
    snprintf(line,sizeof line,"%c 点%s。",br_letter(k),defend?"受威胁时优先回援":"列为主攻方向");
    br_message(t,0,BR_SIDE,-1,line,1);
    bot_log("command: directive team=%d flag=%d defend=%d",t,k,defend);
    return 1;
}
static int br_chat(const char *who,const char *text,int teamChannel){
    if(!text || (*text!='!' && *text!='@'))return 0;
    const char *arg=br_spaces(text+(*text=='!'));
    if(*text=='!' && br_directive(who,arg,teamChannel))return 1;
    char *p=find_player_by_name(who);
    if(!p || bot_index(p)>=0)return *arg=='@';
    int side=player_team(p),sq=player_squad(p);
    if(side<1 || side>2)return *arg=='@';
    BRCall c={.scope=teamChannel?BR_SIDE:BR_LOCAL,.target=-1};
    if(*arg=='@'){
        arg=br_spaces(arg+1);
        c.scope=BR_DIRECT;c.target=br_match(&arg,side);
        if(c.target<0){br_message(side,sq,BR_LOCAL,-1,"未找到指定友军，请用 !sq 查看编号。",1);return 1;}
    }
    if(!br_parse(arg,&c))return c.scope==BR_DIRECT;
    if(c.action==BR_DEFEND)return 1;
    if(c.flag>=0 && (c.flag=br_flag(c.flag))<0)return 1;
    if(c.action==BR_LIST){
        char list[110]="小队成员";int n=(int)strlen(list);
        for(int j=0;j<H->botCount && n<87;j++)if(player_team(H->bots[j])==side &&
           player_squad(H->bots[j])==sq)
            n+=snprintf(list+n,sizeof list-n," @%d%s%s",j,
                (const char *[]){"医","工","援","侦"}[BOT_CLASS(j)&3],br_captain(H->bots[j])?"*":"");
        br_message(side,sq,BR_LOCAL,-1,list,1);return 1;
    }
    if(c.action==ORD_NEGATIVE){br_cancel(p,c.target);return 1;}
    if(!player_soldier(p))return 1;
    if(br_human[side] && H->frame-br_human[side]<30)return 1;
    br_human[side]=H->frame;
    if(c.action==ORD_GO_GO_GO || c.action==BR_SUPPORT){
        if(!br_plan(p,c))br_message(side,sq,BR_LOCAL,-1,"暂时无人可响应，或目标不可达。",1);
    }else if(c.action==ORD_AFFIRMATIVE){
        br_squads[side][sq>=1 && sq<=32?sq:0].last=H->frame;
    }else if(g_ordN<8){
        g_ord[g_ordN++]=(OrderEv){p,c.target>=0?H->bots[c.target]:NULL,(unsigned)c.action};
    }
    return 1;
}
/* GO_GO_GO carries no flag id. Use the caller's forward cone when the
   player leads. A missing or ambiguous heading keeps the squad objective. */
static int br_facing(char *p){
    char *so=player_soldier(p);float pos[3],yaw;
    if(!so || player_vehicle(p) || !safe_read(so+OFF_SOLDIER_POS,pos,12) ||
       !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw))return -1;
    int side=player_team(p),best=-1;float value=-1e5f;
    for(int k=0;k<32;k++){
        BPFlag *a=bp_flags+k;
        if(!a->valid || k>=g_flagN || a->identity!=g_flag[k] || flag_ours(k,side))continue;
        float x=a->pos[0]-pos[0],z=a->pos[2]-pos[2],r=hypotf(x,z);
        if(!(r>5 && r<500))continue;
        float dot=(sinf(yaw)*x+cosf(yaw)*z)/r;
        if(dot<.86f)continue;
        float score=dot-.00024f*r;
        if(score>value){value=score;best=k;}
    }
    return best;
}
static int br_order(int k){
    OrderEv *e=g_ord+k;char *p=e->from;
    br_only=NULL;
    if(!p || !bf_member(p))return 1;
    int i=e->to?bot_index(e->to):-1,t=player_team(p);
    if(t<1 || t>2)return 1;
    int player=bot_index(p)<0;
    if(player && br_captain(p) && (e->type==ORD_GO_GO_GO || e->type==ORD_NEGATIVE))i=-1;
    if(i>=0 && player_team(e->to)!=t)return 1;
    if(i>=0)br_only=e->to;
    if(e->type==ORD_GO_GO_GO){
        int goal=player && br_captain(p)?br_facing(p):-1;
        int count=br_plan(p,(BRCall){ORD_GO_GO_GO,i>=0?BR_DIRECT:BR_LOCAL,goal,i});
        if(player && !count)br_message(t,player_squad(p),BR_LOCAL,-1,"队友暂时无法转进。",1);
        return 1;
    }
    if(e->type==ORD_NEGATIVE)br_cancel(p,i);
    if(e->type==ORD_AFFIRMATIVE){
        int q=player_squad(p);
        if(q>=1 && q<=32)br_squads[t][q].last=H->frame;
        return 1;
    }
    return 0;
}
static void br_board_call(int i){
    char *p=H->bots[i];int t=player_team(p),q=player_squad(p);
    if(t<1 || t>2 || q<1 || q>32)return;
    br_message(t,q,BR_LOCAL,i,"准备转点，上车！最多等五秒。",0);
    if(H->frame-br_voice[t]>210){bot_say(i,ORD_GET_IN);br_voice[t]=H->frame;}
}
static void br_ride_arrived(int i,char *caller){
    int j=bot_index(caller);
    if(j<0){br_message(player_team(caller),player_squad(caller),BR_LOCAL,-1,"接应载具已到，等你五秒。",1);return;}
    if(j<0 || j>=H->botCount || !br_free(j,player_team(H->bots[i])) || g_boardUntil[j])return;
    char *driver=H->bots[i],*v=player_vehicle(driver);
    if(!v || bot_dist_to(j,driver)>23 || !vehicle_free_seats(v,caller))return;
    BotDrive *d=DRIVE(j);
    player_name(driver,d->follow,sizeof d->follow);
    d->on=d->manual=1;d->mode=2;g_boardVeh[j]=v;g_boardUntil[j]=H->frame+290;
    br_ack(j,driver,1);
}
static void br_player_support(int t){
    static char *body[3];static float previous[3];static unsigned after[3];
    char *p=br_first[t];
    if(!p || !bf_member(p) || !br_captain(p) || player_vehicle(p)){body[t]=NULL;return;}
    char *so=player_soldier(p);
    if(!so){body[t]=NULL;return;}
    float hp=soldier_health(so);
    if(body[t]==so && hp>0 && hp<55 && hp<previous[t]-2 && H->frame>=after[t]){
        if(br_plan(p,(BRCall){BR_SUPPORT,BR_LOCAL,-1,-1}))after[t]=H->frame+720;
    }
    body[t]=so;previous[t]=hp;
}
static void br_tick(void){
    unsigned f=H->frame;
    if(f%15 || !g_brain)return;
    for(int t=1;t<=2;t++){
        BPCommand *c=bp_command+t;
        if(!c->pending || !c->ready || c->native || bp_occupied(t) ||
           (c->announced && f-c->announced<1800) || (br_team_msg[t] && f-br_team_msg[t]<1080))continue;
        char line[100];
        if(c->rescue>=0 && c->main>=0)
            snprintf(line,sizeof line,"主攻 %c，附近友军回援 %c。",br_letter(c->main),br_letter(c->rescue));
        else if(c->main>=0 && c->other>=0)
            snprintf(line,sizeof line,"主攻 %c，分兵牵制 %c。",br_letter(c->main),br_letter(c->other));
        else if(c->main>=0)snprintf(line,sizeof line,"集中进攻 %c 点。",br_letter(c->main));
        else if(c->rescue>=0)snprintf(line,sizeof line,"就近回援 %c 点。",br_letter(c->rescue));
        else {c->pending=0;continue;}
        br_message(t,0,BR_SIDE,-1,line,0);
        if(br_team_msg[t]==f){c->announced=f;c->pending=0;}
    }
    br_player_support(1);br_player_support(2);
    static unsigned asked[MAX_BOTS];
    for(int j=0;j<H->botCount;j++){
        char *p=H->bots[j];int t=player_team(p),q=player_squad(p);
        if(t<1 || t>2 || q<1 || q>32 || f<br_next[t] || f<asked[j] ||
           !player_soldier(p) || (j+f/15)%4)continue;
        BRSquad *s=&br_squads[t][q];
        if(br_driver(p)){
            char *v=player_vehicle(p);float hp=vehicle_health_frac(v);
            if(hp>.1f && hp<.53f){
                br_message(t,q,BR_SIDE,j,"载具受损，需要工程兵维修和掩护！",0);
                if(!g_repVeh[j])repair_call_by(p,v);
                br_plan(p,(BRCall){BR_SUPPORT,BR_SIDE,-1,-1});
                asked[j]=f+1200;br_next[t]=f+180;continue;
            }
        }
        if(!bp_team[j].mobile || bp_team[j].body!=player_soldier(p))continue;
        int leader=s->leader==p,k=bp_strategy_goal(t,q);
        int pressure=bp_since_hit(j)<90 && soldier_health(bp_team[j].body)<55;
        if(pressure){
            int scope=leader?BR_SIDE:BR_LOCAL;
            if(br_plan(p,(BRCall){BR_SUPPORT,scope,-1,-1})){
                asked[j]=f+780;br_next[t]=f+155;continue;
            }
        }
        if(k<0 || !br_free(j,t))continue;
        float distance=bp_metres(bp_flags[k].pos,bp_team[j].position);
        if(distance>145 && !is_pilot_bot(j) && !g_sRider[j]){
            for(int a=0;a<H->botCount;a++){
                char *d=H->bots[a],*v;float x[3];
                if(a==j || player_team(d)!=t || !is_pilot_bot(a) ||
                   !(v=player_vehicle(d)) || rd32(d+0x14e0)!=0 || g_rideFor[a] ||
                   !vehicle_pos(v,x) || bp_metres(x,bp_team[j].position)>62 ||
                   vehicle_kind(v)!=VK_LIGHT || vehicle_speed(v)>8 || !vehicle_free_seats(v,p))continue;
                br_only=d;ride_request(p);br_only=NULL;
                if(g_rideFor[a]==p){
                    if(player_squad(d)==q)br_message(t,q,BR_LOCAL,j,"转点，能搭个顺风车吗？",0);
                    asked[j]=f+1600;br_next[t]=f+150;
                }
                break;
            }
        }
        if(!leader || f<br_next[t] || distance<28 || distance>145 ||
           (s->last && f-s->last<(s->flag==k?1260:540)))continue;
        s->last=f;s->flag=k;
        int scope=bp_flags[k].contact[t] && bp_flags[k].friends[t]<3?BR_SIDE:BR_LOCAL;
        int target=-1;
        if(scope==BR_LOCAL && (bf_mix(j+f)%3)==0){
            for(int i=0;i<H->botCount;i++)if(i!=j && bp_team[i].squad==q && br_free(i,t)){
                target=i;scope=BR_DIRECT;break;
            }
        }
        if(br_plan(p,(BRCall){ORD_GO_GO_GO,scope,k,target})){
            asked[j]=f+600;br_next[t]=f+180;
        }
    }
}
