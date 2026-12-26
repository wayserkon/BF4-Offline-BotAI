"""Offline cost-to-go tables for multi-level objectives, derived from local trial rays."""
import argparse
import heapq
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


def build(file, probe, goal, street, output):
    data = file.read_bytes()
    magic, level, x, z, c, w, h, layers = HEADER.unpack_from(data)
    n = w*h*layers
    if (magic != 0x3556414e or not .39 < c <= 1.5 or not 1 <= min(w,h) <= max(w,h) <= 290
            or layers != 6 or len(data) != HEADER.size + n*7 or not np.isfinite([x,z,*goal,street]).all()
            or goal[1]-street < 4):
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
    plane = street+.32*(goal[1]-street)
    cross = (y[u] < plane) & (y[v] >= plane)
    back = {}
    for a,b,p,k,r in zip(u.tolist(), v.tolist(), cost.astype(int).tolist(),
                         (1+6*d+v%6).tolist(), cross.tolist()):
        back.setdefault(b, []).append((a,p,k,r))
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
    # Each action is a heading plus the exact destination layer. A zero cost
    # marks a terminal state, 65535 is unreachable. Only export dry nodes.
    valid = np.flatnonzero(np.minimum.reduce([f[0] for f in fields]) < 1350)
    rows = np.zeros((len(valid),5),'<u4')
    rows[:,0] = valid
    rows[:,1] = y[valid].view('<u4')
    for k,(val,step) in enumerate(fields):
        rows[:,2+k] = val[valid].astype('u4') + (step[valid].astype('u4')<<16)
    header = struct.pack('<4s32s6f4I',b'BFR1',level,x,z,c,*goal,w,h,len(fields),len(valid))
    output.write_bytes(header + rows.tobytes())
    print('states',len(valid),'bytes',output.stat().st_size)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('file','probe','output'):
        p.add_argument(name,type=Path)
    p.add_argument('--goal',nargs=3,type=float,required=True)
    p.add_argument('--street',type=float,required=True)
    args = p.parse_args()
    build(args.file,args.probe.resolve(),args.goal,args.street,args.output)
