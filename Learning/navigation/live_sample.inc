/* Disposable, explicitly enabled local trial. Compiled only by BuildLive.ps1.
   Keep one full numeric frame in memory, append once, never overwrite a run. */
#include <wchar.h>
#include "live_path.h"

static void bp_live_name(wchar_t *path,const wchar_t *name){
    wcscpy(path,bp_live_directory);
    wcscat(path,name);
}
static HANDLE bp_live_create(const wchar_t *name){
    wchar_t path[MAX_PATH];
    bp_live_name(path,name);
    return CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
}
static int bp_live_write(HANDLE h,const char *data,DWORD n){
    DWORD written=0;
    return WriteFile(h,data,n,&written,NULL) && n==written;
}
static HANDLE bp_live_start(void){
    wchar_t path[MAX_PATH];
    char enabled[4];
    bp_live_name(path,L"\\live.arm");
    if(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES &&
       (GetEnvironmentVariableA("BF4_NAV_LIVE",enabled,sizeof enabled)!=1 || enabled[0]!='1'))
        return INVALID_HANDLE_VALUE;
    size_t len=0;
    while(len<sizeof g_nav->level && g_nav->level[len]){
        char c=g_nav->level[len++];
        if(!((c>='a'&&c<='z') || (c>='A'&&c<='Z') || (c>='0'&&c<='9') || c=='_'))
            return INVALID_HANDLE_VALUE;
    }
    if(!len || len==sizeof g_nav->level)return INVALID_HANDLE_VALUE;
    HANDLE tag=bp_live_create(L"\\trace.map");
    if(tag==INVALID_HANDLE_VALUE)return INVALID_HANDLE_VALUE;
    int ok=bp_live_write(tag,g_nav->level,(DWORD)len);
    CloseHandle(tag);
    if(!ok)return INVALID_HANDLE_VALUE;
    HANDLE trace=bp_live_create(L"\\trace.csv");
    static const char header[]=
        "sec,count,slot,life,team,x,y,z,yaw,hp,tx,ty,tz,wx,wy,wz,hit,hx,hy,hz,"
        "frame,mode,enemy,manual,medic,partner,sprint,sx,sz,"
        "q1x,q1y,q1z,q2x,q2y,q2z,q3x,q3y,q3z,q4x,q4y,q4z,"
        "flag,owner,fx,fy,fz,hold,cover,give,place,"
        "rawx,rawy,rawz,planx,planz,bendx,bendz,fine,pk,pn,vault,jump,escape,egress,wallpass,decision,pursuit,lipprobe,lipvault,end\n";
    if(trace!=INVALID_HANDLE_VALUE && !bp_live_write(trace,header,sizeof header-1)){
        CloseHandle(trace);
        return INVALID_HANDLE_VALUE;
    }
    return trace;
}

static void bp_live_sample(void){
    static HANDLE trace;
    static unsigned serial,sequence;
    static ULONGLONG start,next;
    static char *body[MAX_BOTS];
    static int life[MAX_BOTS];
    static char buffer[1024*MAX_BOTS];
    if(trace==INVALID_HANDLE_VALUE || !g_nav || g_navBuilding || H->botCount<=0)return;
    ULONGLONG now=GetTickCount64();
    if(now<next)return;
    if(!trace){
        trace=bp_live_start();
        if(trace==INVALID_HANDLE_VALUE)return;
        start=next=now;
        serial=g_nav->serial;
    }
    /* One map per recording, even if the server rotates. */
    if(g_nav->serial!=serial){
        CloseHandle(trace);trace=INVALID_HANDLE_VALUE;return;
    }
    next+=250;if(next<=now)next=now+250;
    sequence++;
    int flag=0,rays=0;
    size_t used=0;
    for(int i=0;i<H->botCount && i<MAX_BOTS;i++){
        char *pl=H->bots[i],*so=pl?player_soldier(pl):NULL;
        float pos[3],yaw,hp;
        if(!so || player_vehicle(pl) || !safe_read(so+OFF_SOLDIER_POS,pos,12) ||
           !safe_read(so+OFF_SOLDIER_YAW,&yaw,4) || !isfinite(yaw) || !sane_pos(pos) ||
           !isfinite(hp=soldier_health(so)) || hp<=0){
            body[i]=NULL;continue;
        }
        int team=player_team(pl);
        if(team!=1 && team!=2)continue;
        if(body[i]!=so){life[i]++;body[i]=so;}
        BotDrive *d=DRIVE(i);
        const BPLiveSteer *s=bp_live_steer+i;
        int steering=s->frame==H->frame && d->mode && !d->enemy;
        float unknown[3]={NAN,NAN,NAN};
        const float *goal=steering?s->goal:unknown;
        int k=g_pathK[i],n=g_pathN[i];
        int valid=steering && k>=0 && k<n && n<=BOT_PATH_MAX;
        const float *w=valid?g_path[i]+3*k:unknown;
        float sx=steering?s->x:NAN,sz=steering?s->z:NAN;
        /* One horizontal chest-height ray towards the current steering
           target for a rotating quarter of the slots. Never infer a
           collision from a loop, or a missing ray from a clear result. */
        int blocked=-1;
        float hit[3]={NAN,NAN,NAN},normal[3];
        if(steering && (sequence+i)%4==0 && rays<16){
            float dx=sx-pos[0],dz=sz-pos[2],len=hypotf(dx,dz);
            if(len>.2f && isfinite(len)){
                float f=fminf(1.f,4.f/len);
                float a[]={pos[0],pos[1]+1.15f,pos[2]};
                float b[]={pos[0]+dx*f,a[1],pos[2]+dz*f};
                RayHit save=g_lastHit;
                bp_live_ray_ready=0;
                int result=ray_hit(a,b,hit,normal);
                g_lastHit=save;
                rays++;
                if(bp_live_ray_ready)blocked=result>0?1:0;
            }
        }
#define BP_LIVE_APPEND(...) do { \
            int added=snprintf(buffer+used,sizeof buffer-used,__VA_ARGS__); \
            if(added<0 || (size_t)added>=sizeof buffer-used)return; \
            used+=(size_t)added; \
        }while(0)
        BP_LIVE_APPEND("%.3f,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.2f,"
                       "%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%s,%.3f,%.3f,%.3f,"
                       "%u,%d,%d,%d,%d,%d,%d,%.3f,%.3f",
            .001*(now-start),H->botCount,i,life[i],team,pos[0],pos[1],pos[2],yaw,hp,
            goal[0],goal[1],goal[2],w[0],w[1],w[2],blocked<0?"nan":blocked?"1":"0",
            hit[0],hit[1],hit[2],H->frame,d->mode,!!d->enemy,d->manual,
            bp_team[i].medic,bp_team[i].partner,d->sprint,sx,sz);
        for(int j=1;j<=4;j++){
            const float *q=valid && k+j<n?g_path[i]+3*(k+j):unknown;
            BP_LIVE_APPEND(",%.3f,%.3f,%.3f",q[0],q[1],q[2]);
        }
        /* Distribute the flag snapshot over rows rather than duplicating
           the entire list per soldier. The flag is unrelated to this slot. */
        while(flag<g_flagN && flag<32 &&
             (!bp_flags[flag].valid || !g_flag[flag] || bp_flags[flag].identity!=g_flag[flag]))flag++;
        if(flag<g_flagN && flag<32){
            float *q=bp_flags[flag].pos;
            int owner=flag_ours(flag,1)?1:flag_ours(flag,2)?2:0;
            BP_LIVE_APPEND(",%d,%d,%.3f,%.3f,%.3f",flag,owner,q[0],q[1],q[2]);
            flag++;
        }else BP_LIVE_APPEND(",nan,nan,nan,nan,nan");
        const BPLiveOrder *order=bp_live_order+i;
        const float *raw=steering?s->raw:unknown,*plan=steering?s->plan:unknown,*bend=steering?s->bend:unknown;
        int source=steering && order->life==so && H->frame-order->frame<=30 &&
            order->mode==d->mode && order->x==d->tx && order->z==d->tz ? order->id:0;
        BP_LIVE_APPEND(",%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,"
                       "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,0\n",
            g_hold[i],g_inCover[i],!!g_giveOn[i],!!g_placeAt[i],
            raw[0],raw[1],raw[2],plan[0],plan[1],bend[0],bend[1],
            steering?s->fine:-1,valid?k:-1,steering?n:-1,
            H->frame<d->vaultUntil,H->frame>=d->jumpStart && H->frame<d->jumpUntil,
            steering && s->escape,steering && bp_live_exit[i]==H->frame,
            steering && s->wallpass,source,steering && bp_live_chase[i]==H->frame,
            bp_lips[i].body==so && bp_lips[i].attempt && H->frame-bp_lips[i].attempt<15,
            bp_lips[i].body==so && bp_lips[i].accepted && H->frame-bp_lips[i].accepted<VA_FRAMES);
#undef BP_LIVE_APPEND
    }
    if(used){
        buffer[used-2]='1';
        if(!bp_live_write(trace,buffer,(DWORD)used)){
            CloseHandle(trace);trace=INVALID_HANDLE_VALUE;
        }
    }
}
