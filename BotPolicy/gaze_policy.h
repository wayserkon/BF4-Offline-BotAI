/* Shared by the simulated controller and the server. Angles in radians,
   angular velocities in rad/s. No target information beyond the aim solution. */
#ifndef BP_GAZE_POLICY
#define BP_GAZE_POLICY
#ifdef __CUDACC__
#define BPG_FN static __device__ __forceinline__
#else
#include <math.h>
#define BPG_FN static inline
#endif
BPG_FN float bpg_clip(float v){return fmaxf(-1.f,fminf(1.f,v));}
BPG_FN float bpg_error(float speed){
    float x=fmaxf(0.f,speed);
    /* Radians. d²error/dspeed² = .00152 throughout the physical range. */
    return x*(.0035f+.00076f*x);
}
BPG_FN float bpg_impulse(float previous,float raw,float dt){
    return fmaxf(.72f*fminf(raw,20.f),previous*powf(.80f,dt));
}
BPG_FN float bpg_flick_scale(float roll){
    return roll<.02f?.16f:1.f;
}
BPG_FN float bpg_direction_scale(float x,float y){
    return fmaxf(1,.50f/fmaxf(.0001f,hypotf(x,y)));
}
/* Shared across axes and mirrored directions. At rest with zero residual
   and a stationary target, output is exactly zero for any network weights. */
BPG_FN float bpg_motor(const float *w,float err,float other,float velocity,
                        float tracking,float speed,float distance,float rate){
    float sign=err<0?-1.f:1.f;
    float x[6]={fabsf(err)/(.18f+fabsf(err)),fabsf(other)/(.18f+fabsf(other)),
        bpg_clip(sign*velocity/rate),bpg_clip(sign*tracking),fminf(1,speed/7),
        fminf(1,distance/70)};
    float a=w[54],b=w[55];
    for(int j=0;j<6;j++){
        float z=w[36+j];
        for(int k=0;k<6;k++)z+=w[j*6+k]*x[k];
        float h=tanhf(z);
        a+=w[42+j]*h;b+=w[48+j]*h;
    }
    float gain=13.f+10.f*tanhf(a),lead=.5f+.5f*tanhf(b);
    return bpg_clip((err*gain+lead*tracking)/rate);
}
#undef BPG_FN
#endif
