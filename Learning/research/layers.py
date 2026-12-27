"""Project 4 Hz trace alerts onto saved NAV5 walkable surfaces. No live game access."""
import argparse
import json
from pathlib import Path
import sys
import numpy as np
from catalog import HEADER
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from compare_motion import report, segments


def grid(path):
    raw=path.read_bytes()
    magic,name,x,z,step,w,h,n=HEADER.unpack_from(raw)
    size=w*h*n
    if magic!=b'NAV5' or min(w,h,step)<=0 or n!=6 or len(raw)!=HEADER.size+7*size:
        raise ValueError('Need a complete NAV5 grid')
    y=np.frombuffer(raw,'<f4',size,HEADER.size)
    flags,edges,fences=np.frombuffer(raw,'u1',size*3,HEADER.size+4*size).reshape(3,size)
    i=np.flatnonzero((flags&1) & np.isfinite(y))
    return name.rstrip(b'\0').decode(),step,np.column_stack((
        x+step*((i//n)%w),y[i],z+step*(i//n//w),edges[i],fences[i]))


def analyze(nav, tracks):
    name,step,nodes=grid(nav)
    data={'map':name,'cell':step,'nodes':len(nodes),'runs':[]}
    for track in tracks:
        rows=np.loadtxt(track,delimiter=',',skiprows=1,ndmin=2)
        seconds,alerts=report(rows)
        tail=rows[rows[:,0]>=rows[-1,0]-100]
        batches=list(segments(tail))
        cases=[]
        for duration,slot,t0,travel,delta,_ in sorted(alerts['loop'],reverse=True):
            part=next(b for b in batches if b[0,2]==slot and b[0,0]-.01<=t0<=b[-1,0]+.01)
            pts=part[(part[:,0]>=t0-.01)&(part[:,0]<=t0+duration+.01),5:8]
            center=np.median(pts,axis=0)
            nearby=nodes[(abs(nodes[:,0]-center[0])<12)&(abs(nodes[:,2]-center[2])<12)]
            if not len(nearby):
                raise ValueError('No nearby surfaces. Check the map.')
            ds=np.linalg.norm(pts[:,None,:]-nearby[None,:,:3],axis=2)
            nearest=nearby[ds.argmin(axis=1)]
            multilevel=np.any((abs(nearest[:,None,0]-nearby[None,:,0])<.1)&
                              (abs(nearest[:,None,2]-nearby[None,:,2])<.1)&
                              (abs(nearest[:,None,1]-nearby[None,:,1])>=2),axis=1)
            deg=[int(v).bit_count() for v in nearest[:,3]]
            cases.append(dict(slot=slot,start=t0,duration=duration,travel=travel,net=delta,
                center=center.round(2).tolist(),bounds=np.ptp(pts,axis=0).round(2).tolist(),
                stacked=round(float(multilevel.mean()),3),outside=round(float((ds.min(1)>2).mean()),3),
                median_edges=float(np.median(deg)),points=pts.round(2).tolist(),nodes=nearby.round(2).tolist()))
        stats={key:[len({r[1] for r in alerts[key]}),round(sum(r[0] for r in alerts[key]),1)]
               for key in ('idle','loop','turn')}
        info=dict(run=track.stem,exposure=round(seconds,1),stats=stats)
        print(info)
        for case in cases[:2]:
            print({k:v for k,v in case.items() if k not in ('nodes','points')})
        data['runs'].append(dict(**info,cases=cases))
    return data


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('nav',type=Path)
    parser.add_argument('out',type=Path)
    parser.add_argument('tracks',nargs='+',type=Path)
    args=parser.parse_args()
    args.out.write_text(json.dumps(analyze(args.nav,args.tracks),allow_nan=False),encoding='utf-8')
