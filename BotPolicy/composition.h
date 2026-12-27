#ifndef BF_COMPOSITION_H
#define BF_COMPOSITION_H
/* Non-pilot roster only. Supply and armour pressure decay independently. */
typedef struct { unsigned at[3][8],last[3]; int index[3]; } BFNeeds;
typedef struct {unsigned since,at,reserved;char *volunteer;} BFShortage;
static inline int bf_need_support(BFShortage *gap,unsigned f,int empty,int contact,int accessible){
    if(gap->reserved && f>=gap->reserved){gap->reserved=0;gap->volunteer=NULL;}
    if(!empty || accessible || f<gap->at || f-gap->at>720)gap->since=gap->at=0;
    if(empty && contact && !accessible){
        if(!gap->since)gap->since=f;
        gap->at=f;
    }
    return gap->since && f-gap->since>=540;
}
static inline int bf_spare(int old,const int *count,const int *squad){
    int n=count[0]+count[1]+count[2]+count[3];
    if(n<8 || old<0 || old>3 || old==2 || squad[2] || count[2]*3>=n)return 0;
    if(old==0)return squad[0]>1 && count[0]>(n+3)/4;
    if(old==1)return squad[1]>1 && count[1]>(n+5)/6;
    return count[3]>(n+7)/8;
}
static inline void bf_demand(BFNeeds *p,int category,unsigned f,int priority){
    if(category<0 || category>2 || !f)return;
    if(!priority && p->last[category] && f-p->last[category]<90)return;
    p->last[category]=f;
    for(int k=0;k<(priority?3:1);k++)
        p->at[category][p->index[category]++%8]=f;
}
static inline int bf_count_need(const BFNeeds *p,int category,unsigned f){
    int n=0;
    for(int k=0;k<8;k++)if(p->at[category][k] && f-p->at[category][k]<1800)n++;
    return n;
}
static inline int bf_role(int current,const int *count,const int *ready,const int *squad,
                          const BFNeeds *p,unsigned f){
    int n=count[0]+count[1]+count[2]+count[3];
    if(n<8 || (unsigned)current>=4)return current;
    int floor[4]={(n+3)/4,(n+5)/6,(n+5)/6,(n+7)/8};
    if(count[current]<=floor[current] || (current==0 && squad[0]<=1))return current;
    int need[3];
    for(int j=0;j<3;j++)need[j]=bf_count_need(p,j,f);
    int target[4]={floor[0],n/4,n/4,n/5};
    if(ready[0]*6<n || !squad[0] || need[0]>=5)target[0]++;
    if(need[1])target[1]+=need[1]>=3?2:1;
    if(need[2]>=2)target[2]+=need[2]>=5?2:1;
    int best=current,score=0;
    for(int j=0;j<4;j++){
        if(j==current || count[j]>=target[j] || count[j]*3>=n)continue;
        int debt=target[j]-count[j],surplus=count[current]-target[current];
        // Restore diversity before discretionary changes. A squad with
        // one defibrillator does not donate its last medic.
        int v=4*(debt+surplus-1)+(!squad[j]?2:0)+(ready[j]*7<n?1:0);
        if(count[j]<floor[j])v+=30;
        if(j==0 && (!squad[0] || ready[0]*6<n))v+=6;
        if(j==1 && need[1])v+=need[1]>=3?4:2;
        if(j==2 && need[2]>=2)v+=need[2]>=5?4:2;
        if(v>score){score=v;best=j;}
    }
    return best;
}
/* An isolated squad benefits from one radio carrier. Draw once at
   redeployment, after the regular staffing policy has priced shortages.
   Never trade away its only medic, engineer or supplier. */
static inline int bf_relay_role(int current,int choice,const int *count,const int *ready,
                                const int *squad,const BFNeeds *need,unsigned f,
                                float intent,unsigned roll){
    int n=count[0]+count[1]+count[2]+count[3];
    if(!(intent>0 && intent<=1) || n<8 || (unsigned)current>3 ||
       (unsigned)choice>3 || roll%1000>=intent*930.f)return choice;
    int minimum[]={(n+3)/4,(n+5)/6,(n+5)/6};
    for(int k=0;k<3;k++){
        int demand=bf_count_need(need,k,f);
        if(count[k]<minimum[k] || (k==0 && (!squad[0] || ready[0]*6<n)) ||
           (demand && (current==k || choice==k || count[k]<n/4+1)))return choice;
    }
    if(current==3)return squad[3]==1?3:choice;
    if(squad[3] || squad[current]<2 || count[current]<=minimum[current] ||
       count[3]*4>=n || (current==0 && ready[0]*6<=n))return choice;
    return 3;
}
#endif
