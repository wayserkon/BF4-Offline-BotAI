// Each thread runs an independent symmetric 3v3 encounter.
// A lane is an abstraction of mobility and exposure, not a BF4 raycast.
#define R 32
#define T 8
#define H 32
#define W 903
__device__ float unit(float v){return fminf(1.f,fmaxf(0.f,v));}
__device__ float random01(unsigned &s){
    s^=s<<13;s^=s>>17;s^=s<<7;return (s>>8)*5.96046448e-8f;
}
__device__ void policy(const float *w,const float *x,float *h,float *p){
    for(int j=0;j<H;j++){
        float v=w[640+j];
        for(int k=0;k<20;k++)v+=w[k*H+j]*x[k<16?k:k+12];
        h[j]=tanhf(v);
    }
    float best=-1e9f,sum=0;
    for(int a=0;a<7;a++){
        float v=w[896+a];
        for(int j=0;j<H;j++)v+=w[672+j*7+a]*h[j];
        p[a]=((int)x[16]&(1<<a))?v:-1e9f;
        best=fmaxf(best,p[a]);
    }
    for(int a=0;a<7;a++){p[a]=expf(p[a]-best);sum+=p[a];}
    for(int a=0;a<7;a++)p[a]/=sum;
}
extern "C" __global__ void arena(const float *w,const float *foe,const float *terrain,
                                 float *out,int n,int maps,unsigned seed,int eval){
    int id=blockIdx.x*blockDim.x+threadIdx.x;
    if(id>=n)return;
    unsigned s=seed+id*2667235761u;if(!s)s=1u;
    const float *grid=terrain+8*(int)(random01(s)*maps);
    float hp[6],dist[6],move[6],risk[6],skill[6],smoke=0;
    int level[6]={},lane[6],ammo[6],act[6],last[6],quiet[6];
    float hazard=.55f+random01(s)*.85f, span=13+random01(s)*8;
    for(int i=0;i<6;i++){
        dist[i]=span+random01(s)*4;
        hp[i]=.53f+.47f*random01(s);lane[i]=1;move[i]=0;
        skill[i]=.65f+.7f*random01(s);
        risk[i]=random01(s);ammo[i]=random01(s)<.30f;last[i]=1;quiet[i]=0;
    }
    for(int t=0;t<T;t++){
        float *step=out+((id*T+t)*6)*R;
        float dice[6][5];
        for(int i=0;i<6;i++)for(int j=0;j<7;j++)dice[i][j]=random01(s);
        int screen=0;
        for(int i=0;i<6;i++){
            float *x=step+i*R;
            for(int j=0;j<R;j++)x[j]=0;
            act[i]=-1;if(hp[i]<=0)continue;
            int side=i/3,sign=side?-1:1,peer=side*3;
            float rise=0,range=40,close=0,contact=0,advance=0,left=0,right=0;
            for(int j=0;j<6;j++)if(hp[j]>0 && j!=i){
                if(j/3==side){
                    if(fabsf(dist[i]-dist[j])<15){
                        close+=.5f;contact+=risk[j]>.49f?.5f:0;
                        advance+=move[j]>.1f?.5f:0;
                        left+=last[j]==2?.5f:0;right+=last[j]==3?.5f:0;
                    }
                }else{
                    float r=fabsf(dist[i]+dist[j])+fabsf(lane[i]-lane[j])*5;
                    if(r<range){range=r;rise=(level[j]-level[i])*.5f;}
                }
            }
            int l=lane[i]-sign,r=lane[i]+sign;
            x[0]=hp[i];x[1]=close;x[2]=contact;x[3]=advance;
            x[4]=unit(range/40);x[5]=risk[i];x[6]=move[i];x[7]=unit(quiet[i]/3.f);
            x[8]=smoke>0;x[9]=ammo[i] && smoke<=0 && range>=11;
            x[10]=l>=0 && l<=2?grid[l]:0;x[11]=r>=0 && r<=2?grid[r]:0;
            x[12]=unit(grid[lane[i]]);
            x[13]=(i-peer)*.5f;x[14]=left;x[15]=right;
            x[16]=3+4*(x[10]>.48f)+8*(x[11]>.48f)+16*x[9];x[20]=1;
            x[28]=level[i]?0:grid[6];x[29]=level[i]?0:grid[7];
            x[30]=unit(rise);x[31]=unit(-rise);
            x[16]+=32*(x[28]>.48f)+64*(x[29]>.48f);
            float h[H],p[7];policy(side?foe:w,x,h,p);
            int a=0;
            if(eval && eval!=4 && !side){
                for(int j=1;j<7;j++)if(p[j]>p[a])a=j;
                if(eval==2)a=1;
                if(eval==3)a=(x[9]&&risk[i]>.5f)?4:(x[13]==0 && contact>0)?0:
                    (x[7]>.3f && x[10]>.48f)?2:(x[7]>.3f && x[11]>.48f)?3:1;
            }else{
                float u=dice[i][0];
                while(a<6 && u>=p[a])u-=p[a++];
                if(!p[a])a=1;
            }
            x[17]=act[i]=a;x[18]=p[a];
            screen+=a==4;
        }
        smoke=screen?2:fmaxf(0,smoke-1);
        float progress[2]={},taken[6]={},dealt[6]={},fight[2]={},lost[2]={};
        for(int i=0;i<6;i++)if(act[i]>=0){
            int a=act[i],side=i/3;
            float before=dist[i];
            if(a==4)ammo[i]=0;
            if(a>=5)level[i]=a==5?1:-1;
            if(a==2 || a==3)lane[i]+=(a==2?-1:1)*(side?-1:1);
            float speed=(a==1?6.5f:(a==2||a==3)?4.25f:a==4?2.5f:a>=5?3.75f:0);
            dist[i]=fmaxf(-3,before-speed*(a>=5?grid[a+1]:grid[lane[i]])*(.78f+.44f*dice[i][1]));
            move[i]=unit((before-dist[i])/6);
            quiet[i]=move[i]<.18f?quiet[i]+1:0;
            progress[side]+=move[i];
            last[i]=a;
        }
        for(int i=0;i<6;i++)if(act[i]>=0){
            int side=i/3,target=-1;float best=60;
            for(int j=3*(1-side);j<3*(2-side);j++)if(act[j]>=0){
                float r=fabsf(dist[i]+dist[j])+5*fabsf(lane[i]-lane[j]);
                if(r<best){best=r;target=j;}
            }
            if(target<0)continue;
            int j=target;
            float visibility=(smoke>0 && best>7 && (lane[i]==1 || lane[j]==1))?.23f:1.f;
            // Separated floors reduce contact until approaches converge near the point.
            if(level[i]!=level[j] && best>5)visibility*=level[i]<0 || level[j]<0?.38f:.74f;
            float chance=visibility*unit(1.18f-best/49)*(.7f+.3f*grid[lane[j]]);
            if(act[i]==4 || dice[i][2]>chance)continue;
            step[i*R+22]=1;fight[side]+=1;
            float cross=lane[i]!=lane[j]?1.18f:1;
            float cover=(act[j]==0?.76f:1)*(.64f+.36f*step[j*R+12]-.12f*grid[3+lane[j]]);
            if(level[i]>level[j] && best>5)cross*=1.11f;
            float amount=hazard*skill[i]*cross*cover*(act[i]==0?1.26f:1)*(.13f+.29f*dice[i][3]);
            taken[j]+=amount;dealt[i]=amount;
        }
        float control[2]={};
        for(int i=0;i<6;i++)if(act[i]>=0){
            int side=i/3;
            taken[i]=fminf(hp[i],taken[i]);
            hp[i]-=taken[i];
            risk[i]=unit(.43f*risk[i]+2*taken[i]+.24f*step[i*R+22]+.08f*dice[i][4]);
            if(hp[i]<=0)lost[side]++;
            else if(dist[i]<3)control[side]++;
        }
        for(int i=0;i<6;i++){
            int side=i/3,other=1-side;float *x=step+i*R;
            x[24]=(t==T-1);x[25]=control[side]>control[other];x[27]=progress[side];
            x[19]=.18f*progress[side]+.04f*fight[side]+.11f*(lost[other]-lost[side])+
                   .39f*(x[25]-(control[side]<control[other]));
            if(act[i]<0)continue;
            x[21]=move[i];x[23]=hp[i]<=0;x[26]=taken[i];
            x[19]+=.22f*move[i]+.18f*dealt[i]-.64f*taken[i]-.37f*x[23]+.06f*x[22]
                 -.09f*(quiet[i]>2 && !x[22])-.18f*(act[i]==4 && screen>1)
                 +.10f*(act[i]==0 && x[22] && progress[side]>.5f)
                 +.28f*(act[i]==4 && screen==1)*x[5]*unit(progress[side]-move[i]);
        }
    }
}
// Clipped policy gradient for the sampled action and an entropy bonus.
extern "C" __global__ void gradients(const float *w,const float *rows,const float *adv,float *g,int n){
    int i=blockIdx.x*blockDim.x+threadIdx.x;
    if(i>=n)return;
    const float *x=rows+i*R;
    float h[H],p[7];policy(w,x,h,p);
    int a=(int)x[17];float ratio=p[a]/x[18],v=adv[i],entropy=0;
    v=((v>0 && ratio>1.18f)||(v<0 && ratio<.82f))?0:ratio*v;
    for(int j=0;j<7;j++)entropy-=p[j]*logf(fmaxf(p[j],1e-9f));
    float *b=g+i*71;
    for(int j=0;j<7;j++)b[j]=v*((j==a)-p[j])-.075f*p[j]*(logf(fmaxf(p[j],1e-9f))+entropy);
    for(int k=0;k<H;k++){
        float z=0;
        for(int j=0;j<7;j++)z+=w[672+k*7+j]*b[j];
        b[7+k]=h[k];b[39+k]=(1-h[k]*h[k])*z;
    }
}
extern "C" __global__ void optimize(float *w,float *m,float *v,const float *rows,const float *g,int n,float lr,float b1,float b2){
    int j=blockIdx.x,t=threadIdx.x;
    __shared__ float sum[128];float d=0;
    for(int i=t;i<n;i+=128){
        const float *b=g+i*71;
        if(j<640)d+=rows[i*R+j/32+(j>=512?12:0)]*b[39+j%32];
        else if(j<672)d+=b[39+j-640];
        else if(j<896)d+=b[7+(j-672)/7]*b[(j-672)%7];
        else d+=b[j-896];
    }
    sum[t]=d;__syncthreads();
    for(int k=64;k;k>>=1){if(t<k)sum[t]+=sum[t+k];__syncthreads();}
    if(!t){
        d=sum[0]/n;m[j]=.9f*m[j]+.1f*d;v[j]=.999f*v[j]+.001f*d*d;
        w[j]+=lr*(m[j]/b1)/(sqrtf(v[j]/b2)+1e-6f);
    }
}
