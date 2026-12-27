"""Validate firing schedules with observed round feedback, never synthetic gear values."""
import argparse
import os
os.environ['OPENBLAS_NUM_THREADS']='1'
from pathlib import Path
import re
import numpy as np

START = re.compile(r'(\d\d):(\d\d):(\d\d) cadence: b=(\d+) gun=([^ ]+) role=([0-3]) mode=([012]) ms=\d+ range=([\d.]+) area=([\d.]+) speed=([\d.]+) ads=(\d) mods=(\d) perk=(\d) period=([\d.]+)')
END = re.compile(r'(\d\d):(\d\d):(\d\d) cadence: result b=(\d+) mode=([012]) rounds=(\d+) damage=([\d.]+) loss=([\d.]+) eligible=(\d) shared=(\d)')
GUNS = re.findall(r'\{"([^"]+)",', (Path(__file__).resolve().parents[1]/'BotPolicy/weapons.h').read_text(encoding='utf8'))

def pairs(lines):
    pending={}
    for line in lines:
        if 'hooked ServerPlayerManager' in line or 'core: shutdown' in line:
            pending.clear()
        if 'cadence: ' not in line:continue
        begin=START.match(line)
        m=begin or END.match(line)
        if not m:continue
        h,minute,s,slot=map(int,m.groups()[:4])
        t=h*3600+minute*60+s
        if begin:
            pending[slot]=t,m.groups()[4:]
            continue
        if slot not in pending:continue
        then,(gun,role,mode,rng,area,speed,ads,mods,perk,period)=pending.pop(slot)
        if mode!=m[5] or (t-then)%86400>2 or m[9]!='1' or gun not in GUNS:continue
        if ads not in '0123' or mods not in '01' or perk not in '01':continue
        rounds,damage,loss=int(m[6]),float(m[7]),float(m[8])
        if not 1<=rounds<=18 or (m[10]=='1' and damage<=0):continue
        change=damage if damage>0 else loss
        reward=.72*min(1,change/100)+.28*min(1,change/(25*rounds))
        yield (int(mode),int(role),GUNS.index(gun),float(rng),float(area),float(speed),
               float(period),int(ads),int(mods),int(perk),int(damage>0),reward)

def design(rows):
    mode,role,gun,rng,area,speed,period=rows[:,:7].T
    # The sight field is an observed phase. Zero is unknown, not hip fire.
    # mods and perk report availability only, not the modifiers themselves.
    sights=np.eye(4)[rows[:,7].astype(int),1:]
    x=np.column_stack((np.ones(len(rows)),np.minimum(rng/60,1),area,np.minimum(speed/6.4,1),
                      np.where(period>0,(period-90)/50,0),period>0,
                      sights,np.eye(4)[role.astype(int)]*.5,np.eye(len(GUNS))[gun.astype(int)]*.35))
    by_mode=(np.eye(3)[mode.astype(int),:,None]*x[:,None,:]).reshape(len(x),-1)
    return x,np.column_stack((x,by_mode))

def fit(x,y):
    return np.linalg.solve(x.T@x+np.eye(x.shape[1])*4,x.T@y)

def evaluate(rows):
    print('pairs',len(rows),'confirmed damage, known sights, mods, perk',*(rows[:,j].astype(bool).sum() for j in (10,7,8,9)))
    base,full=design(rows)
    y=rows[:,-1]
    cut=len(y)*3//4
    counts=np.bincount(rows[cut:,0].astype(int),minlength=3)
    print('held-out actions',counts)
    if cut<300:
        print('insufficient training data')
        return False
    predictions=[y[:cut].mean()]+[np.clip(x[cut:]@fit(x[:cut],y[:cut]),0,1) for x in (base,full)]
    errors=[np.mean((p-y[cut:])**2) for p in predictions]
    print('holdout',len(y)-cut,'mean/context/with schedule MSE',*errors)
    # Observational association is insufficient for turning on a policy.
    # Reject weak candidates before any subsequent controlled trial.
    direct=[np.bincount(part[part[:,10]>0,0].astype(int),minlength=3)
            for part in (rows[:cut],rows[cut:])]
    print('direct damage by schedule, train/test',*direct)
    if counts.min()<20 or min(a.min() for a in direct)==0:
        print('insufficient action coverage or missing direct damage for a schedule')
        return False
    return errors[-1]<.98*min(errors[:2])

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('logs',nargs='+',type=Path)
    args=p.parse_args()
    records=[]
    for path in args.logs:
        with path.open(encoding='utf8',errors='replace') as f:
            records.extend(pairs(f))
    if not records:raise ValueError('No matched cadence feedback')
    print('candidate for controlled trial',evaluate(np.array(records)))
