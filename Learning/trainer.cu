// 8 inputs, 16 ReLU units and 4 logits. Two networks per candidate.
// Each block computes mean gradients for one minibatch, no float atomics.
#define B 128
#define W 212
extern "C" __global__ void gradients(const float *weights, const float *data,
                                    const float *params, float *grad, int offset) {
    int m=blockIdx.y, t=threadIdx.x;
    const float *w=weights+m*2*W;
    const float *x=data+((offset+blockIdx.x)*B+t)*16;
    const float *param=params+m*3;
    __shared__ float features[8][B], hidden[32][B], output[8][B], back[32][B];
    for(int i=0;i<8;i++)features[i][t]=x[i];
    float z[8];
    for(int a=0;a<2;a++){
        const float *v=w+a*W;
        for(int k=0;k<4;k++)z[4*a+k]=v[208+k];
        for(int h=0;h<16;h++){
            float y=v[128+h];
            for(int j=0;j<8;j++)y+=x[j]*v[j*16+h];
            y=fmaxf(0.f,y);
            hidden[16*a+h][t]=y;
            for(int k=0;k<4;k++)z[4*a+k]+=y*v[144+4*h+k];
        }
    }
    float peak=fmaxf(fmaxf(z[0],z[1]),fmaxf(z[2],z[3])), total=0;
    for(int k=0;k<4;k++){z[k]=expf(z[k]-peak);total+=z[k];}
    float value=0, r[4];
    for(int k=0;k<4;k++){
        float p=z[k]/total, demo=x[8+k], judge=z[k+4];
        z[k]=p;
        float loss=fmaxf(-judge,0.f)+log1pf(expf(-fabsf(judge)));
        r[k]=x[12+k]-param[0]*loss-param[1]*logf(p+1e-9f);
        value+=p*r[k];
        output[4+k][t]=(demo+p)/(1.f+expf(-judge))-demo;
    }
    for(int k=0;k<4;k++)output[k][t]=param[2]*(z[k]-x[8+k])-z[k]*(r[k]-value);
    for(int a=0;a<2;a++)for(int h=0;h<16;h++){
        float d=0;
        for(int k=0;k<4;k++)d+=w[a*W+144+4*h+k]*output[a*4+k][t];
        back[a*16+h][t]=hidden[a*16+h][t]>0?d:0;
    }
    __syncthreads();
    for(int j=t;j<2*W;j+=B){
        int a=j/W,i=j%W;
        float sum=0;
        if(i<128)for(int s=0;s<B;s++)sum+=features[i/16][s]*back[16*a+i%16][s];
        else if(i<144)for(int s=0;s<B;s++)sum+=back[16*a+i-128][s];
        else if(i<208)for(int s=0;s<B;s++)sum+=hidden[16*a+(i-144)/4][s]*output[4*a+i%4][s];
        else for(int s=0;s<B;s++)sum+=output[4*a+i-208][s];
        grad[(m*gridDim.x+blockIdx.x)*2*W+j]=sum/B;
    }
}
extern "C" __global__ void optimize(float *w, float *mom, float *var, const float *grad,
                                    int batches, float alpha, float beta, float bias1, float bias2) {
    int j=blockIdx.x*blockDim.x+threadIdx.x,m=blockIdx.y;
    if(j>=2*W)return;
    float d=0;
    for(int q=0;q<batches;q++)d+=grad[(m*batches+q)*2*W+j];
    d/=batches;
    int i=m*2*W+j;
    mom[i]=.9f*mom[i]+.1f*d;
    var[i]=.999f*var[i]+.001f*d*d;
    w[i]-=(j<W?alpha:beta)*mom[i]/bias1/(sqrtf(var[i]/bias2)+1e-8f);
}
