"""Compare the compiled policy header to Python on observed and random states."""
from mappo import np,Path,export,softmax,logits,read_actor
import argparse
import tempfile
import subprocess
import shutil


def verify(zig,actor,paths):
    w=read_actor(actor) if actor else np.zeros((17,3))
    rng=np.random.default_rng(4875)
    a=rng.random((4096,27))
    a[:,4]=rng.integers(0,2,len(a))
    a[:,18]=a[:,18]*2-1
    for path in paths:
        with np.load(path,allow_pickle=False) as data:a=np.vstack([a,data['a']])
    p=softmax(logits(a,w))
    inputs=np.column_stack([a[:,10:26],a[:,4]]).astype('f')
    src=Path(__file__).resolve().parents[1]/'BotPolicy'
    with tempfile.TemporaryDirectory() as f:
        d=Path(f)
        for name in ('pace_weights.h','pace.h','coop.h'):shutil.copy(src/name,d)
        export(w,d/'coop_weights.h')
        (d/'test.c').write_text(r'''
#include <stdio.h>
#include "coop.h"
int main(int argc,char **argv){
    FILE *in=fopen(argv[1],"rb"),*out=fopen(argv[2],"wb");
    if(!in || !out)return 1;
    float x[17],p[4];
    int base;
    while(fread(x,sizeof x,1,in)){
        p[3]=bf_actor(x,(int)x[16],p,&base);
        if(p[3]<0 || (x[16] && !p[3]) || fwrite(p,sizeof p,1,out)!=1)return 2;
    }
    x[15]=NAN;
    if(bf_actor(x,0,p,&base)!=-1)return 3;
    fclose(in);fclose(out);
    return 0;
}''',encoding='ascii')
        binary=d/'test.exe'
        subprocess.run([zig,'cc','-O2',d/'test.c','-o',binary],check=True)
        inputs.tofile(d/'in.bin')
        subprocess.run([binary,d/'in.bin',d/'out.bin'],check=True)
        result=np.fromfile(d/'out.bin',dtype='f').reshape(-1,4)
    error=np.max(abs(result[:,:3]-p))
    if not error<2e-5 or not (result[:,3]==p.argmax(1)).all():
        raise ValueError(('C / Python mismatch',error,np.sum(result[:,3]!=p.argmax(1))))
    print('Agreement',len(p),'decisions, max probability error',error)


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('zig',type=Path)
    parser.add_argument('--actor',type=Path)
    parser.add_argument('--folder',type=Path)
    args=parser.parse_args()
    verify(args.zig,args.actor,sorted(args.folder.glob('*.npz')) if args.folder else [])
