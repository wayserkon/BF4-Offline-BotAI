using System;
using System.Diagnostics;
class Benchmark {
    static void Main(){
        var x=new float[512];var y=new float[256];var z=new float[256];
        var rng=new Random(991);
        using(var gpu=new CudaPolicy()){
            double max=0;
            for(int n=0;n<64;n++){
                for(int j=0;j<x.Length;j++)x[j]=(float)rng.NextDouble();
                for(int j=7;j<x.Length;j+=16)x[j]=-1-x[j];
                Policy.Run(x,y);gpu.Run(x,z);
                for(int j=0;j<y.Length;j++)max=Math.Max(max,Math.Abs(y[j]-z[j]));
            }
            Console.WriteLine("64 batches, max error = "+max);
            if(!(max<.0001))throw new Exception("GPU results differ");
            foreach(bool useGpu in new[]{false,true}){
                var timer=Stopwatch.StartNew();
                for(int i=0;i<1000;i++)if(useGpu)gpu.Run(x,y);else Policy.Run(x,y);
                Console.WriteLine((useGpu?"GPU":"CPU")+" ms/batch "+timer.Elapsed.TotalMilliseconds/1000);
            }
        }
    }
}
