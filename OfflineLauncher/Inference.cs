using System;
using System.Runtime.InteropServices;

internal static class Policy {
    internal static void Run(float[] x,float[] y) {
        for(int i=0;i<64;i++){
            var w=x[i*8+7]<0?MovementWeights.Data:ModelWeights.Data;
            for(int k=0;k<4;k++)y[i*4+k]=w[208+k];
            for(int h=0;h<16;h++){
                float v=w[128+h];
                for(int j=0;j<8;j++)v+=x[i*8+j]*w[j*16+h];
                if(v>0)for(int k=0;k<4;k++)y[i*4+k]+=v*w[144+4*h+k];
            }
        }
    }
}

// One CUDA context on the worker thread. No device initialization in the game.
internal sealed class CudaPolicy : IDisposable {
    const string Driver="nvcuda.dll";
    [DllImport(Driver)] static extern int cuInit(uint flags);
    [DllImport(Driver)] static extern int cuDeviceGet(out int d,int index);
    [DllImport(Driver)] static extern int cuCtxCreate_v2(out IntPtr c,uint flags,int d);
    [DllImport(Driver)] static extern int cuCtxDestroy_v2(IntPtr c);
    [DllImport(Driver)] static extern int cuModuleLoadData(out IntPtr m,[MarshalAs(UnmanagedType.LPStr)]string text);
    [DllImport(Driver)] static extern int cuModuleGetFunction(out IntPtr f,IntPtr m,string name);
    [DllImport(Driver)] static extern int cuMemAlloc_v2(out long p,ulong n);
    [DllImport(Driver)] static extern int cuMemcpyHtoD_v2(long p,[In]float[] x,ulong n);
    [DllImport(Driver)] static extern int cuMemcpyDtoH_v2([Out]float[] y,long p,ulong n);
    [DllImport(Driver)] static extern int cuLaunchKernel(IntPtr f,uint gx,uint gy,uint gz,uint bx,uint by,uint bz,
        uint shared,IntPtr stream,IntPtr[] args,IntPtr extra);
    IntPtr context,function;
    readonly IntPtr[] args=new IntPtr[3];
    readonly long[] ptr=new long[3];
    static void Check(int code){if(code!=0)throw new InvalidOperationException("CUDA "+code);}
    internal CudaPolicy(){
        try{
            int dev;
            Check(cuInit(0));Check(cuDeviceGet(out dev,0));
            Check(cuCtxCreate_v2(out context,4,dev));
            IntPtr mod;
            Check(cuModuleLoadData(out mod,Kernel));
            Check(cuModuleGetFunction(out function,mod,"decide"));
            for(int j=0;j<3;j++){
                Check(cuMemAlloc_v2(out ptr[j],2048));
                args[j]=Marshal.AllocHGlobal(8);
                Marshal.WriteInt64(args[j],ptr[j]);
            }
            var w=new float[424];
            Array.Copy(ModelWeights.Data,w,212);
            Array.Copy(MovementWeights.Data,0,w,212,212);
            Check(cuMemcpyHtoD_v2(ptr[1],w,(ulong)w.Length*4));
            var x=new float[512];var a=new float[256];var b=new float[256];
            var rng=new Random(4901);
            for(int i=0;i<x.Length;i++)x[i]=(float)rng.NextDouble();
            for(int i=7;i<x.Length;i+=16)x[i]=-1-x[i];
            Policy.Run(x,a);Run(x,b);
            for(int i=0;i<a.Length;i++)if(!(Math.Abs(a[i]-b[i])<.0001f))
                throw new InvalidOperationException("GPU 输出校验失败");
        }catch{Dispose();throw;}
    }
    internal void Run(float[] x,float[] y){
        Check(cuMemcpyHtoD_v2(ptr[0],x,2048));
        Check(cuLaunchKernel(function,4,1,1,64,1,1,0,IntPtr.Zero,args,IntPtr.Zero));
        Check(cuMemcpyDtoH_v2(y,ptr[2],1024));
    }
    public void Dispose(){
        for(int i=0;i<3;i++)if(args[i]!=IntPtr.Zero){
            Marshal.FreeHGlobal(args[i]);args[i]=IntPtr.Zero;
        }
        if(context!=IntPtr.Zero){cuCtxDestroy_v2(context);context=IntPtr.Zero;}
    }

    // One lane per bot/action pair. Rows of W1 and W2 have 16 and 4 floats.
    const string Kernel=@"
.version 6.4
.target sm_52
.address_size 64
.visible .entry decide(.param .u64 x,.param .u64 w,.param .u64 y){
    .reg .u32 r<9>;
    .reg .u64 a<16>;
    .reg .f32 f<6>;
    .reg .pred p;
    ld.param.u64 a0,[x];
    ld.param.u64 a1,[w];
    ld.param.u64 a2,[y];
    mov.u32 r0,%ctaid.x;
    mov.u32 r1,%tid.x;
    mad.lo.u32 r2,r0,64,r1;
    shr.u32 r3,r2,2;
    and.b32 r4,r2,3;
    mad.wide.u32 a3,r3,32,a0;
    ld.global.f32 f5,[a3+28];
    setp.lt.f32 p,f5,0f00000000;
    @p add.u64 a1,a1,848;
    mad.wide.u32 a4,r4,4,a1;
    mad.wide.u32 a5,r2,4,a2;
    ld.global.f32 f0,[a4+832];
    mov.u32 r5,0;
H:
    mad.wide.u32 a6,r5,4,a1;
    ld.global.f32 f1,[a6+512];
    mov.u32 r6,0;
J:
    mad.wide.u32 a7,r6,4,a3;
    mad.wide.u32 a8,r6,64,a6;
    ld.global.f32 f2,[a7];
    ld.global.f32 f3,[a8];
    fma.rn.f32 f1,f2,f3,f1;
    add.u32 r6,r6,1;
    setp.lt.u32 p,r6,8;
    @p bra J;
    max.f32 f1,f1,0f00000000;
    mad.wide.u32 a9,r5,16,a4;
    ld.global.f32 f4,[a9+576];
    fma.rn.f32 f0,f1,f4,f0;
    add.u32 r5,r5,1;
    setp.lt.u32 p,r5,16;
    @p bra H;
    st.global.f32 [a5],f0;
    ret;
}";
}
