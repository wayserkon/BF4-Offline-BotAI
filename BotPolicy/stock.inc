/* Same eight weapon slots and counters as upstream player_ammo.
   Reading the selected gadget can otherwise make a full rifle look dry. */
static int bf_stock(char *so,int slot,int *mag,int *reserve){
    if(!so || (unsigned)slot>=8)return 0;
    char *wc=(char *)rd64(so+0x7f0);
    if(!wc || rd64(wc)!=(uint64_t)EXE(0x0210a430))return 0;
    char *w=(char *)rd64(wc+0x830+8*slot);
    if(!w || rd64(w)!=(uint64_t)EXE(0x021065d0))return 0;
    char *f=(char *)rd64(w+0x200);
    if(!f || !safe_read(f+OFF_WF_MAG,mag,4) || !safe_read(f+OFF_WF_RESERVE,reserve,4))return 0;
    return *mag>=0 && *mag<=300 && *reserve>=0 && *reserve<=2000;
}
static int bf_primary(char *pl,int *mag,int *reserve){
    return bf_stock(player_soldier(pl),0,mag,reserve);
}
#include "stores.h"
typedef struct {
    char *life;
    int before,type;
    unsigned deadline;
    float point[3];
} BFUse;
static BFUse bf_check[MAX_BOTS];
static void bf_confirm_area(int,int,const float *,unsigned);
static void bf_record_use(int i,int type,const float *point){
    BFUse *u=bf_check+i;u->life=player_soldier(H->bots[i]);u->type=type;
    u->deadline=H->frame+(type?80:26);
    if(point)memcpy(u->point,point,12);
    int m,r;
    u->before=bf_stock(u->life,type?6:0,&m,&r)?m+r:-1;
}
static void bf_verify_use(int i,char *so){
    BFUse *u=bf_check+i;
    if(!u->deadline || (H->frame+i)%6)return;
    if(!so||u->life!=so){u->deadline=0;return;}
    int m,r,k=u->type?6:0;
    int mask=u->before>0 && bf_stock(so,k,&m,&r) && m+r<u->before?1<<k:0;
    if(mask || H->frame>=u->deadline){
        if(mask && u->type)bf_confirm_area(i,u->type,u->point,u->deadline-80);
        bot_log("field: counter b=%d kind=%d mask=%d",i,u->type,mask);
        u->deadline=0;
    }
}
