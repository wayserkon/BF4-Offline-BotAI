#ifndef BF_ROUTE_MODEL
#define BF_ROUTE_MODEL
#include <math.h>
/* Small, round-local LinUCB. Inverse precision of ridge regression updated
   by Sherman-Morrison. No data or player identifiers leave the server. */
enum { BF_DIM=9 };
typedef struct {
    unsigned examples;
    double inverse[BF_DIM][BF_DIM],weights[BF_DIM];
} BFRouter;

static inline void bf_router_reset(BFRouter *r){
    *r=(BFRouter){0};
    for(int j=0;j<BF_DIM;j++)r->inverse[j][j]=.5;
}
static inline double bf_predict(const BFRouter *r,const float *x,double *ax,double *var){
    double mean=0;
    *var=0;
    for(int j=0;j<BF_DIM;j++){
        double v=0;
        for(int k=0;k<BF_DIM;k++)v+=r->inverse[j][k]*x[k];
        ax[j]=v;
        *var+=x[j]*v;
        mean+=x[j]*r->weights[j];
    }
    return mean;
}
static inline double bf_rank(const BFRouter *r,const float *x){
    double ax[BF_DIM],var;
    double q=bf_predict(r,x,ax,&var);
    return q+.23*sqrt(fmax(0,var));
}
static inline int bf_learn(BFRouter *r,const float *x,float outcome){
    if(!(outcome>=0 && outcome<=1))return 0;
    for(int j=0;j<BF_DIM;j++)if(!(fabsf(x[j])<=1))return 0;
    double ax[BF_DIM],var;
    double err=outcome-bf_predict(r,x,ax,&var);
    if(!isfinite(err) || !(var>=0))return 0;
    for(int j=0;j<BF_DIM;j++){
        double scale=ax[j]/(1+var);
        r->weights[j]+=scale*err;
        for(int k=0;k<BF_DIM;k++)r->inverse[j][k]-=scale*ax[k];
    }
    r->examples++;
    return 1;
}
static inline float bf_route_result(float displacement,float approach){
    if(!isfinite(displacement) || !isfinite(approach) || displacement<0)return -1;
    return .7f*fminf(1,displacement/6)+.3f*fmaxf(0,fminf(1,approach/4));
}
#endif
