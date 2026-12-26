"""Derive coarse route choices from the local NAV5 cache. No map assets are exported."""
import struct,subprocess,hashlib,os
from pathlib import Path
from network import np

HELD=('XP3_MarketPl','MP_Prison')
TRAIN=('MP_Abandoned','MP_Resort','MP_Siege','XP0_Metro','XP3_Prpganda')

def sample(path,n=4096,seed=17):
    data=Path(path).read_bytes()
    magic,_,x,z,cell,w,h,l=struct.unpack_from('<I32s3f3i',data)
    count=w*h*l
    if magic!=0x3556414e or cell!=2 or l!=6 or min(w,h)<16 or len(data)!=60+count*7:
        raise ValueError('Unsupported navigation file')
    y=np.frombuffer(data,'<f4',count,60).reshape(h,w,l)
    flags=np.frombuffer(data,'u1',count,60+4*count).reshape(y.shape)
    edges=np.frombuffer(data,'u1',count,60+5*count).reshape(y.shape)
    links=np.array([i.bit_count() for i in range(256)])[edges]
    walk=(flags&3==1)&(links>1)&np.isfinite(y)&(abs(y)<1e4)
    sites=np.argwhere(walk[7:-7,7:-7])
    if len(sites)<128:raise ValueError('Sparse navigation grid')
    rng=np.random.default_rng(seed)
    a,b,k=sites[rng.integers(len(sites),size=n*4)].T
    a=a+7;b=b+7
    v=rng.integers(4,size=len(a))
    dx=np.array([1,0,-1,0])[v];dz=np.array([0,1,0,-1])[v]
    base=y[a,b,k]
    # Sample three local bands, near to far. A connectivity proxy,
    # not geometry for line of sight or a guarantee of a complete path.
    qualities=[];rises=[]
    for side in (-1,0,1):
        q=[];rise=np.zeros(len(a))
        for j in (1,2,3,4,5,6):
            offset=side*min(4,j)
            u=a+dz*j+dx*offset;t=b+dx*j-dz*offset
            diff=y[u,t]-base[:,None]
            ok=walk[u,t]&(abs(diff)<(1.5+.55*j))
            score=np.where(ok,.5+.5*links[u,t]/8,0)
            q.append(score.max(1))
            if j==6:rise=np.where(ok.any(1),diff[np.arange(len(a)),score.argmax(1)],0)
        qualities.append(np.mean(q,0));rises.append(np.clip(rise/5,-1,1))
    table=np.array(qualities+rises).T
    idx=np.flatnonzero(table[:,:3].max(1)>.6)[:n]
    if len(idx)<n: raise ValueError('Insufficient walkable terrain')
    rows=np.column_stack(((a*w+b)*l+k,dx,dz))[idx].astype('<i4').tobytes()
    exe=Path(__file__).with_name('arena_probe.exe')
    if not exe.exists():exe=Path(os.environ['LOCALAPPDATA'])/'BF4Offline/tests/engagement-v1/v2/code/arena_probe.exe'
    key=hashlib.sha256(data+rows+exe.read_bytes()).hexdigest()
    cache=exe.parent/'routes'/(key+'.npy')
    if not cache.exists():
        out=subprocess.run([exe,path],input=rows,stdout=subprocess.PIPE,check=True,creationflags=0x08000000)
        routes=np.frombuffer(out.stdout,'<f4').reshape(n,2)
        cache.parent.mkdir(exist_ok=True)
        tmp=cache.with_suffix(f'.{os.getpid()}.tmp')
        with tmp.open('wb') as f:np.save(f,routes)
        os.replace(tmp,cache)
    routes=np.load(cache,allow_pickle=False)
    if routes.shape!=(n,2) or not np.all((routes>=0)&(routes<=1)):raise ValueError('Invalid route data')
    return np.column_stack([table[idx],routes]).astype('f')

def maps(folder,names,n=4096):
    return np.concatenate([sample(Path(folder)/('BotMod_nav5_'+m+'_ConquestLarge0.bin'),n,101+i)
                           for i,m in enumerate(names)])

def random_maps(n=8192):
    rng=np.random.default_rng(7410)
    a=rng.uniform(0,1,(n,6))
    a[:,1]=.25+.75*a[:,1]
    a[:,3:]=2*a[:,3:]-1
    routes=rng.uniform(.45,1,(n,2))*(rng.random((n,2))<.22)
    return np.column_stack([a,routes]).astype('f')
