"""Offline cost-to-go tables for multi-level objectives, derived from local trial rays."""
import argparse
import heapq
import re
import struct
import subprocess
from pathlib import Path
import numpy as np

HEADER = struct.Struct('<I32s3f3i')


def solve(back, targets, size, gate=None):
    """Reverse shortest paths on directed edges. Costs include narrowness and steps."""
    value = [65535] * size
    step = [0] * size
    q = []
    for t in targets:
        heapq.heappush(q, (0, int(t)))
        value[t] = 0
    while q:
        cost, v = heapq.heappop(q)
        if value[v] != cost:
            continue
        for u, price, action, crossing in back.get(v, ()):
            if crossing and gate is not None and u not in gate:
                continue
            cand = price + cost
            if cand < value[u]:
                value[u], step[u] = cand, action
                heapq.heappush(q, (cand, u))
    return np.array(value, '<u2'), np.array(step, 'u1')


def stalls(lines):
    """Cap repeat reports by a single bot. Never treat a jam as a wall."""
    spots={}
    for bot,x,z in re.findall(r'path: bot (\d+) stuck at \(([-\d.]+), ([-\d.]+)\)',lines):
        key=(round(float(x)/2),round(float(z)/2))
        spots.setdefault(key,set()).add(int(bot))
    return [(2*x,2*z,min(1,len(bots)/4)) for (x,z),bots in spots.items() if len(bots)>=2]


def corridor(back, targets, n, X, Z, source, hazards=()):
    """Keep a shortest field and alternatives through separated entrances."""
    if not source.any():
        raise ValueError('No usable approach surface')
    base,step=solve(back,targets,n)
    valid=source & (base<3400)
    if not valid.any():
        raise ValueError('No continuous walk from the approach')
    print('reachable approach samples',valid.sum(),'of',source.sum(),'best',base[valid].min())
    fields=[(base,step)]
    if hazards:
        ids=np.flatnonzero(base<3550)
        risk=np.zeros(n)
        for x,z,weight in hazards:
            distance=(X[ids]-x)**2+(Z[ids]-z)**2
            risk[ids]=np.maximum(risk[ids],weight*np.maximum(0,1-distance/25))
        # Refit a different cost surface with the same physical links.
        safe={v:[(u,p+round(13*risk[u]),k,r) for u,p,k,r in links]
              for v,links in back.items()}
        val,way=solve(safe,targets,n)
        changed=((step!=way)&(base<3000)&(val<3400)).sum()
        if changed>=12 and (valid & (val<3400)).any():
            print('reweighted',len(hazards),'clusters, changed',changed,'directions')
            fields.insert(0,(val,way))
    # Gate alternatives at an intermediate radius. The primary field is
    # always retained, even when the only entrance is a narrow doorway.
    gates=np.array([u for edges in back.values() for u,_,_,cross in edges if cross],dtype=int)
    gates=np.unique(gates[base[gates]<2600])
    if len(gates):
        ids=np.flatnonzero(valid)
        start=ids[base[ids].argmin()]
        for _ in range(12):
            if len(fields)==3 or not len(gates):break
            priority=base[gates]+10*np.hypot(X[gates]-X[start],Z[gates]-Z[start])
            i=gates[priority.argmin()]
            cluster=np.hypot(X[gates]-X[i],Z[gates]-Z[i])<7
            gate=set(gates[cluster].tolist())
            gates=gates[~cluster]
            val,way=solve(back,targets,n,gate)
            good=valid & (val<3400) & (val.astype(int)<base.astype(int)+620)
            if good.sum()<max(10,valid.sum()//10):continue
            if any(np.mean(np.abs(val[good].astype(int)-old[good].astype(int)))<40 for old,_ in fields):continue
            print('alternative entry',round(X[i],2),round(Z[i],2),'samples',good.sum())
            fields.append((val,way))
    return fields


def build(file, probe, goal, street, output, approach=None, feedback=None):
    data = file.read_bytes()
    magic, level, x, z, c, w, h, layers = HEADER.unpack_from(data)
    n = w*h*layers
    if (magic != 0x3556414e or not .39 < c <= 1.5 or not 1 <= min(w,h) <= max(w,h) <= 290
            or layers != 6 or len(data) != HEADER.size + n*7 or not np.isfinite([x,z,*goal]).all()
            or (approach is None and (street is None or not np.isfinite(street) or goal[1]-street < 4))
            or (approach is not None and not np.isfinite(approach).all())):
        raise ValueError('Invalid survey or vertical range')
    y = np.frombuffer(data, '<f4', n, HEADER.size)
    flags = np.frombuffer(data, 'u1', n, HEADER.size+n*4)
    edges = np.frombuffer(subprocess.check_output([probe, file]), '<i4').reshape(n,8)
    deg = (edges >= 0).sum(1)
    X = x + c*(np.arange(n)//6 % w)
    Z = z + c*(np.arange(n)//6 // w)
    dry = ((flags & 3) == 1) & np.isfinite(y) & (deg > 0)
    near = np.hypot(X-goal[0],Z-goal[2])
    targets = np.flatnonzero(dry & (deg >= 6) & (abs(y-goal[1]) < 1.15) & (near <= 3))
    if not len(targets):
        raise ValueError('No walkable capture surface')
    u,d = np.nonzero(edges >= 0)
    v = edges[u,d]
    rise = y[v]-y[u]
    ok = dry[u] & dry[v] & (rise > -1.25) & (rise <= .61)
    # Reject diagonal corner cuts at a wall.
    ok &= (d%2 == 0) | ((edges[u,(d-1)%8] >= 0) & (edges[u,(d+1)%8] >= 0))
    u,v,d,rise = (a[ok] for a in (u,v,d,rise))
    cost = np.rint(10*(c*np.where(d%2,1.414,1)+abs(rise)*.6 + (8-deg[v])**2*.035))
    if approach is not None:
        radius=np.hypot(approach[0]-goal[0],approach[2]-goal[2])*.55
        cross=(near[u]>=radius)&(near[v]<radius)
    else:
        plane = street+.32*(goal[1]-street)
        cross = (y[u] < plane) & (y[v] >= plane)
    back = {}
    for a,b,p,k,r in zip(u.tolist(), v.tolist(), cost.astype(int).tolist(),
                         (1+6*d+v%6).tolist(), cross.tolist()):
        back.setdefault(b, []).append((a,p,k,r))
    if approach is not None:
        source=dry & (abs(y-approach[1])<1.5) & (np.hypot(X-approach[0],Z-approach[2])<18)
        hazards=[]
        if feedback:
            from field_audit import read_rounds
            name=level.split(b'\0')[0].decode('ascii')
            for match,events in read_rounds(*feedback):
                if name==match+'_ConquestLarge0':
                    hazards.extend(stalls(events))
            if not hazards:raise ValueError('No repeated stalls on this map')
        fields=corridor(back,targets,n,X,Z,source,hazards)
        return write_field(output,fields,y,level,x,z,c,goal,w,h,True)
    base,_ = solve(back,targets,n)
    gates = np.unique(u[cross & (base[u] < 540)])
    fields = []
    while len(gates) and len(fields)<3:
        i = gates[base[gates].argmin()]
        cluster = np.hypot(X[gates]-X[i],Z[gates]-Z[i]) < 4
        val,step = solve(back,targets,n,set(gates[cluster].tolist()))
        gates = gates[~cluster]
        count = int(((abs(y-street)<1.2) & (val<1100)).sum())
        if count < 80:
            continue
        print('entry', round(X[i],2),round(Z[i],2),'reachable ground samples',count)
        fields.append((val,step))
    if not fields:
        raise ValueError('No continuous climb from street')
    write_field(output,fields,y,level,x,z,c,goal,w,h,False)


def write_field(output,fields,y,level,x,z,c,goal,w,h,transit):
    # Each action is a heading plus the exact destination layer. A zero cost
    # marks a terminal state, 65535 is unreachable. Only export dry nodes.
    valid = np.flatnonzero(np.minimum.reduce([f[0] for f in fields]) < (3600 if transit else 1350))
    rows = np.zeros((len(valid),5),'<u4')
    rows[:,0] = valid
    rows[:,1] = y[valid].view('<u4')
    for k,(val,step) in enumerate(fields):
        rows[:,2+k] = val[valid].astype('u4') + (step[valid].astype('u4')<<16)
    header = struct.pack('<4s32s6f4I',b'BFR2' if transit else b'BFR1',level,x,z,c,*goal,w,h,len(fields),len(valid))
    output.write_bytes(header + rows.tobytes())
    print('states',len(valid),'bytes',output.stat().st_size)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('file','probe','output'):
        p.add_argument(name,type=Path)
    p.add_argument('--goal',nargs=3,type=float,required=True)
    mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument('--street',type=float)
    mode.add_argument('--approach',nargs=3,type=float)
    p.add_argument('--feedback',nargs=2,type=Path,metavar=('LOG','SUMMARY'))
    args = p.parse_args()
    if args.feedback and not args.approach:p.error('--feedback needs --approach')
    build(args.file,args.probe.resolve(),args.goal,args.street,args.output,args.approach,args.feedback)
