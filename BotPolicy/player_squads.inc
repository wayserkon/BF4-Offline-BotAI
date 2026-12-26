/* Called on the existing squad tick. A seat belongs to a connected player,
   even while dead, in a vehicle, or choosing a deployment. */
static int bp_player_squads(int team,char **pl,int n,const int human[33],int *moves){
    static unsigned refused[3][33];
    int count[33]={0},kits[33]={0},present=0;
    int squad[MAX_BOTS],available[MAX_BOTS],size=0;
    for(int s=1;s<=32;s++){
        if(human[s])present=1;
        else refused[team][s]=0;
    }
    if(!present)return 0;  /* Leave bot-only teams to the normal allocator. */
    for(int q=0;q<n;q++){
        char *p=pl[q];
        if(player_team(p)!=team)continue;
        int s=player_squad(p),i=bot_index(p);
        if(s<0 || s>32)continue;
        if(s)count[s]++;
        if(i<0)continue;
        squad[i]=s;
        if(s && human[s]){
            kits[s]|=1<<(BOT_CLASS(i)&3);
            continue;
        }
        available[size++]=i;
    }

    /* Use the smallest player squad first. Only consider live combat state
       when there is a real vacancy. Never detach a bot before a transfer. */
    int eligible[MAX_BOTS]={0},scanned=0;
    while(*moves<4){
        int dest=0;
        for(int s=1;s<=32;s++){
            if(!human[s] || count[s]>=SQUAD_SIZE)continue;
            if(refused[team][s] && H->frame-refused[team][s]<120)continue;
            if(!dest || count[s]<count[dest])dest=s;
        }
        if(!dest)break;
        if(!scanned){
            for(int k=0;k<size;k++){
                int i=available[k];
                char *p=H->bots[i];
                if(is_pilot_bot(i) || DRIVE(i)->manual || g_sRider[i] || g_gliding[i] ||
                   g_reviving[i] || g_giveOn[i] || g_placeAt[i] || player_vehicle(p))continue;
                int alive=player_soldier(p)!=NULL;
                if(alive && DRIVE(i)->enemy)continue;
                eligible[i]=alive?1:2;
            }
            scanned=1;
        }
        int best=-1,score=-1;
        for(int k=0;k<size;k++){
            int i=available[k],s=squad[i];
            if(!eligible[i])continue;
            int kit=BOT_CLASS(i)&3;
            int need=(kits[dest]&(1<<kit))?0:kit==0?12:kit==2?10:6;
            int rank=(!s?64:0)+16*eligible[i]+need+(s && count[s]<=1?2:0);
#ifdef BF_FIELD
            if(bp_spawned[i] && H->frame-bp_spawned[i]<=60)rank+=96;
#endif
            if(rank>score){best=i;score=rank;}
        }
        if(best<0)break;
        int src=squad[best];
        eligible[best]=0;
        int ok=set_squad(H->bots[best],dest);
        (*moves)++;
        if(!ok){
            refused[team][dest]=H->frame;
            bot_log("policy: squad-fill rejected team=%d squad=%d",team,dest);
            continue;
        }
        if(src)count[src]--;
        count[dest]++;
        squad[best]=dest;
        kits[dest]|=1<<(BOT_CLASS(best)&3);
        bot_log("policy: squad-fill team=%d squad=%d bot=%d seats=%d",team,dest,best,count[dest]);
    }

    /* Preserve formed squads when the player changes squads. Group new
       arrivals by their usual roster set without using a player's seats. */
#ifdef BF_FIELD
    if(bp_fleet_enabled[team])return 1;
#endif
    for(int k=0;k<size && *moves<4;k++){
        int i=available[k];
        if(squad[i] || DRIVE(i)->manual || is_pilot_bot(i))continue;
        char nm[40];int side;
        int ordinal=roster_ordinal(player_name(H->bots[i],nm,sizeof nm),&side);
        if(ordinal<0 || ordinal>=1000)continue;
        int preferred=roster_set(ordinal),dest=0;
        for(int s=1;s<=32;s++){
            if(human[s] || count[s]>=SQUAD_SIZE)continue;
            if(s==preferred){dest=s;break;}
            if(!dest || count[s]>count[dest])dest=s;
        }
        if(!dest)break;
        if(set_squad(H->bots[i],dest))count[dest]++;
        (*moves)++;
    }
    return 1;
}
