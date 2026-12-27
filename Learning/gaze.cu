/* One 60 Hz simulated encounter per thread. Randomized motor response,
   target reversals, angular movement and signed correlated motor error. */
__device__ void encounter(const float *w,const float *s,float *out,int base){
    float x=s[0],y=s[1],vx=0,vy=0,tx=0,ty=0,prevX=0,prevY=0;
    float score=0,early=0,fine=0,ne=0,nf=0,settled=60,tail=0;
    float peak=0,scale=1;
    for(int i=0;i<60;i++){
        float speed=fmaxf(peak,hypotf(vx,vy));
        if(speed<2.5f)scale=1;
        if(speed>=6)scale=bpg_flick_scale(s[10]);
        float noise=bpg_error(speed)*scale*bpg_direction_scale(s[5],s[6]);
        float ex=x+s[5]*noise,ey=y+s[6]*noise;
        float ux=base?bpg_clip(ex*(1.65f-.85f*fminf(1,fmaxf(0,(s[4]-12)/55)))):
            bpg_motor(w,ex,ey,vx,tx,speed,s[4],5);
        float uy=base?bpg_clip(ey*.72f):bpg_motor(w,ey,ex,vy,ty,speed,s[4],12);
        float rx=ux*s[7],ry=uy*s[8],v=hypotf(rx,ry);
        float r=hypotf(x,y),tol=.006f+.26f/s[4];
        if(r>.35f){early+=v;ne++;}
        if(r<.055f){fine+=v;nf++;}
        if(r<.05f && speed<1.5f && settled==60)settled=i;
        float lateral=i<s[9]?s[2]:-s[2],vertical=i<s[9]?s[3]:0;
        x+=(lateral-rx)/60;y+=(vertical-ry)/60;
        vx+=.32f*(rx-vx);vy+=.32f*(ry-vy);
        peak=bpg_impulse(peak,v,1);
        tx+=.24f*(lateral-tx);ty+=.24f*(vertical-ty);
        float miss=hypotf(x,y);
        if(i>=45)tail+=miss;
        score+=.35f*log1pf(miss/.03f)+.75f*miss/(miss+tol)+
               .28f*noise/(tol+noise)+.09f*hypotf(ux-prevX,uy-prevY);
        prevX=ux;prevY=uy;
    }
    out[0]=score/60;out[1]=settled/60;out[2]=early/fmaxf(1,ne);
    out[3]=fine/fmaxf(1,nf);out[4]=tail/15;out[5]=ne;out[6]=nf;
}
extern "C" __global__ void gradients(const float *w,const float *s,float *out,int n){
    int j=blockIdx.x*128+threadIdx.x;
    encounter(w+blockIdx.y*56,s+j*11,out+(blockIdx.y*n+j)*7,0);
}
extern "C" __global__ void optimize(const float *w,const float *s,float *out,int n){
    int j=blockIdx.x*128+threadIdx.x;
    encounter(w,s+j*11,out+j*7,1);
}
