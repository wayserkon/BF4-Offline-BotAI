"""Check the actual compiled inference against the NumPy reference."""
import argparse
import re
import subprocess
import tempfile
from sequence import model, motion, weights, Path, np
from field15 import analyze


def test_compiled(compiler,src):
    params=np.asarray(re.findall(r'(-?\d\.\d+e[+-]\d+)f',
                       (src/'pace_weights.h').read_text(encoding='ascii')),dtype='f')
    m=model(0,4)
    m.w=[params[:288].reshape(12,24),params[288:312],params[312:384].reshape(24,3),params[384:]]
    if not np.array_equal(params,weights(m)):
        raise ValueError('Invalid parameter order')
    r=np.random.default_rng(50983)
    rows=r.random((4096,4,8),dtype='f')
    rows[:,:,5:]=np.round(rows[:,:,5:])
    for count in (1,2,3):
        x=rows[count::4]
        x[:,:4-count]=x[:,4-count:5-count]
    reference=m.forward(motion(rows.reshape(-1,32))).argmax(1)
    with tempfile.TemporaryDirectory() as folder:
        main=Path(folder)/'probe.c'
        binary=Path(folder)/'probe.exe'
        main.write_text(r'''
#include <stdio.h>
#include "pace.h"
int main(int argc,char **argv){
    FILE *in=fopen(argv[1],"rb");if(!in)return 1;
    BFHistory h={0};float x[12],v[8];
    while(fread(v,sizeof v,1,in)){
        bf_append(&h,v);
        for(int j=0;j<3;j++){
            if(!fread(v,sizeof v,1,in))return 2;
            bf_append(&h,v);
        }
        if(!bf_features(&h,x))return 3;
        printf("%d",bf_q(x));h.count=0;
    }
    fclose(in);return 0;
}
''',encoding='ascii')
        data=Path(folder)/'rows.bin'
        rows.tofile(data)
        subprocess.run([compiler,'cc','-O2','-I',src,main,'-o',binary],check=True)
        out=subprocess.check_output([binary,data]).decode('ascii')
        if out!=''.join(map(str,reference)):
            raise ValueError('Mismatched model decisions')
    print(len(out),'C and NumPy decisions agree',np.bincount(reference))


def test_counts():
    counts=analyze(b'''field: pace b=1 history=4 changed=1 plan=0 smoke=1
field: detour b=2 moved=3.46 forward=-1.3 examples=12
field: followup b=1 plan=0 forward=2.81 hurt=0 contact=1
field: interrupted b=2 plan=1''')
    for k in ('pace_history_4','pace_plan_0','pace_changed_1','away_3m','followup_forward_2m',
              'followup_contact_1','interrupted','smoke_1_plan_0','plan_0_progress','plan_0_contact'):
        if counts.get(k)!=1:raise ValueError(k)
    if 'detour_forward_2m' in counts:raise ValueError('Backtracking counted as progress')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('zig',type=Path)
    test_counts()
    test_compiled(parser.parse_args().zig,Path(__file__).resolve().parents[1]/'BotPolicy')
