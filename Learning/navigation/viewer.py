"""Export the offline viewer. Generated JS contains local map and trial data."""
import argparse
import base64
import csv
import hashlib
import json
import math
import re
import shutil
import sys
from pathlib import Path

import numpy as np

if __package__:
    from .metro_rear import analyze as metro_rear
    from .grid import load_grid
    from .live import PHASES
else:
    from metro_rear import analyze as metro_rear
    from grid import load_grid
    from live import PHASES

HERE = Path(__file__).resolve().parent
sys.path.append(str(HERE.parent))
from compare_motion import report

TITLES = {
    "MP_Prison": "极地监狱", "XP0_Metro": "地铁行动", "XP3_MarketPl": "红桥市场",
    "MP_Siege": "上海之围", "MP_Resort": "度假胜地", "MP_Abandoned": "废弃工厂",
    "XP3_Prpganda": "政宣口号", "MP_Tremors": "破晓行动", "XP1_003": "桂林群山",
    "MP_TheDish": "广播中心", "MP_Naval": "西沙风暴",
}
BASE = 'sec count slot life team x y z yaw hp'.split()
FIELDS = 'slot life team x y z yaw hp tx ty tz wx wy wz hit hx hy hz'.split()
EXTRA = [f'q{k}{c}' for k in range(1,5) for c in 'xyz'] + ['sx', 'sz']


def encode(a, dtype):
    return base64.b64encode(np.ascontiguousarray(a, dtype=dtype).tobytes()).decode('ascii')


def render_grid(g, policy, samples):
    # Delta indices are only one or two adjacent 2D rows apart in the cache.
    delta = np.where(g.neighbors < 0, 0, g.neighbors - np.arange(len(g.ids))[:, None])
    if delta.min() < -32768 or delta.max() > 32767:
        raise ValueError('Map too wide to encode neighbor offsets')
    xyz = g.xyz
    low, mid, high = np.percentile(xyz[:,1], [5,50,95]).tolist()
    meta = dict(name=g.name, n=len(xyz), edges=int((g.neighbors>=0).sum()), step=g.step,
                low=low, high=high, mid=mid, lo=xyz.min(0).tolist(), hi=xyz.max(0).tolist(),
                xyz=encode(xyz,'<f4'), links=encode(delta,'<i2'))
    if policy:
        risk = policy.risk(g)
        if not np.isfinite(risk).all():
            raise ValueError('Non-finite risk')
        meta['risk'] = encode(risk,'<f4')
        meta['riskBounds'] = np.percentile(risk, [5,95]).tolist()
    routes = []
    for item in samples:
        if item['map'] != g.name:
            continue
        for key in ('baseline','learned'):
            path = np.asarray(item[key], dtype=np.int64)
            if len(path)<2 or path.min()<0 or path.max()>=len(xyz) or not np.all(
                    (g.neighbors[path[:-1]]==path[1:,None]).any(axis=1)):
                raise ValueError('Training route incompatible with grid')
        routes.append({k:item[k] for k in ('baseline','learned')})
    meta['routes'] = routes
    return meta


def evidence(frames, slot, t, duration):
    # Use only the marked interval. Do not count an unsampled frame as clear,
    # or a soldier in a tunnel as a neighbor of the one on the roof above it.
    nearby = []
    samples = hits = changes = 0
    goal = None
    for sec, bots, _ in frames:
        if not t-.006 <= sec <= t+duration+.006:
            continue
        b = next((v for v in bots if v[0] == slot), None)
        if b is None:
            continue
        nearby.append(sum(v[2] == b[2] and v[0] != slot and abs(v[4]-b[4]) <= 1.2 and
                          math.hypot(v[3]-b[3], v[5]-b[5]) <= 3 for v in bots))
        if len(b)>14 and b[14] in (0,1):
            samples += 1
            hits += int(b[14])
        current = b[8:11]
        if len(current)<3 or None in current:
            goal = None
        else:
            if goal is not None and math.dist(goal,current)>4:
                changes += 1
            goal = current
    return dict(samples=samples, hits=hits, changes=changes, peak=max(nearby, default=0))


def early_vaults(frames):
    """One event per sampled assisted vault. Cut off the outcome on gaps or respawn."""
    events, prev, pending = [], {}, {}
    active = 32+PHASES.index('lipvault')
    for t, bots, _ in frames:
        for bot in bots:
            slot = bot[0]
            flag = len(bot)>active and bot[active]==1
            last = prev.get(slot)
            if last is None or t-last[0]>.43 or last[1][1:3]!=bot[1:3] or math.dist(
                    last[1][3:6],bot[3:6])>4:
                pending.pop(slot,None)
                last = None
            prev[slot] = (t,bot,flag)
            if flag and (not last or not last[2]):
                events.append(dict(slot=slot,t=t,pos=bot[3:6],net=None))
                pending.setdefault(slot,[]).append(events[-1])
            while pending.get(slot) and t-pending[slot][0]['t']>=4.94:
                event = pending[slot].pop(0)
                event['net'] = round(math.dist(event['pos'], bot[3:6]),2)
    return events


def read_run(path, key):
    tag = path.with_suffix('.map')
    if tag.exists() and tag.read_text().strip().removesuffix('_ConquestLarge0') != key:
        raise ValueError(f'Wrong map for {path.name}')
    with path.open(encoding='utf-8-sig', newline='') as f:
        reader = csv.reader(f)
        header = next(reader, [])
        if header[:10] != BASE or len(set(header)) != len(header):
            raise ValueError('Expected anonymous motion CSV, sec through hp')
        fields = {name:i for i,name in enumerate(header)}
        lookup = [fields.get(k,-1) for k in FIELDS+EXTRA+(PHASES if 'rawx' in fields else [])]
        frames, tracks = [], []
        marked = 'end' in fields
        ended = True
        for line in reader:
            if not line:
                continue
            if len(line) != len(header):
                raise ValueError('Incomplete CSV row. Export only completed recordings.')
            row = [float(x or 'nan') for x in line]
            if not all(math.isfinite(x) for x in row[:10]) or row[4] not in (1,2):
                raise ValueError('Invalid base fields')
            t = row[0]
            if frames and t < frames[-1][0]:
                raise ValueError('Times must be monotonic')
            new_frame = not frames or t != frames[-1][0]
            if marked and ended != new_frame:
                raise ValueError('Broken frame boundary')
            if marked:
                ended = row[fields['end']] == 1
            if new_frame:
                frames.append([t, [], []])
            tracks.append(row[:10])
            bot = [round(row[i],3) if i>=0 and math.isfinite(row[i]) else None for i in lookup]
            if 'hit' not in fields:
                # Legacy records have steering XZ and a different point's Y.
                bot[11:14] = [None]*3
                if ('mode' in fields and not row[fields['mode']]) or ('enemy' in fields and row[fields['enemy']]):
                    bot[8:11] = [None]*3
            if bot[14] != 1:
                bot[15:18] = [None]*3
            while bot[-1] is None:
                bot.pop()
            frames[-1][1].append(bot)
            if 'flag' in fields and math.isfinite(row[fields['flag']]):
                flag = [row[fields[k]] for k in ('flag','owner','fx','fy','fz')]
                if all(math.isfinite(n) for n in flag):
                    frames[-1][2].append(flag)
    if not frames or not ended:
        raise ValueError('Empty recording or incomplete final frame')
    exposure, events = report(np.array(tracks))
    marks = []
    for kind in ['loop','idle']:
        for duration, slot, t0, travel, net, pos in events[kind]:
            marks.append(dict(kind=kind,slot=slot,t=t0,duration=duration,walk=travel,net=net,pos=list(pos),
                              **evidence(frames,slot,t0,duration)))
    marks.sort(key=lambda a:-a['duration'])
    rear = None
    if (key=='XP0_Metro' and 'tz' in fields and tag.exists() and
            tag.read_text().strip()=='XP0_Metro_ConquestLarge0'):
        rear = metro_rear(path)
    return dict(frames=frames, marks=marks, vaults=early_vaults(frames),
                exposure=round(exposure,1), rays='hit' in fields, rear=rear)


def dump(folder, name, obj):
    tmp = folder/(name+'.tmp')
    tmp.write_text('window.receiveData('+json.dumps(name)+','+
                   json.dumps(obj,ensure_ascii=False,allow_nan=False,separators=(',',':'))+');',
                   encoding='utf8')
    tmp.replace(folder/name)


def export(args):
    out = args.out
    out.mkdir(exist_ok=True,parents=True)
    marker = out/'.bf4-navigation'
    if any(out.iterdir()) and not marker.is_file():
        raise ValueError('Use a new output directory, separate from the private data')
    marker.touch()
    policy, routes, metrics = None, [], {}
    if args.model:
        if __package__:
            from .train import load_policy
        else:
            from train import load_policy
        metrics = json.loads((args.model/'metrics.json').read_text(encoding='utf8'))
        weights = args.model/'policy.npz'
        if hashlib.sha256(weights.read_bytes()).hexdigest() != metrics['model_sha256']:
            raise ValueError('Mismatched policy and training metrics')
        policy = load_policy(weights)
        routes = metrics['routes']
    maps = {}
    for path in sorted(args.grid_dir.glob('BotMod_nav5_*_ConquestLarge0.bin')):
        key = path.name[len('BotMod_nav5_'):-len('_ConquestLarge0.bin')]
        if not re.fullmatch('[A-Za-z0-9_]+',key) or (args.maps and key not in args.maps):
            continue
        g = load_grid(path)
        if g.name != key+'_ConquestLarge0':
            raise ValueError(f'Unexpected internal map name for {key}')
        known = metrics.get('maps', {}).get(g.name)
        if known and hashlib.sha256(path.read_bytes()).hexdigest() != known['sha256']:
            raise ValueError(f'{key} cache changed since training. Re-export without --model or retrain.')
        data = render_grid(g,policy,routes)
        data['trainingMap'] = metrics.get('map') == g.name
        dump(out,key+'.js',data)
        maps[key] = dict(key=key, title=TITLES.get(key,key), runs=[])
    if not maps:
        raise ValueError('No matching BF4 NAV5 caches')
    for spec in args.run:
        target, sep, raw = spec.partition('=')
        key, _, label = target.partition(':')
        label = label.strip()
        if len(label)>36 or not label.isprintable():
            raise ValueError('Use a short printable run label (up to 36 characters)')
        if not sep or key not in maps:
            raise ValueError('Use --run MP_Prison=path/to/trace.csv with matching grid')
        runs = maps[key]['runs']
        name = f'{key}-run{len(runs)}.js'
        run = read_run(Path(raw),key)
        dump(out,name,run)
        runs.append(dict(file=name, label=label, duration=run['frames'][-1][0],rays=run['rays'],
                         phases=any(len(b)>32 for f in run['frames'] for b in f[1]), vaults=len(run['vaults'])))
        print(f"{key} {name}: {len(run['frames'])} frames, {len(run['marks'])} events")
    order = list(TITLES)+sorted(set(maps)-set(TITLES))
    manifest = [maps[key] for key in order if key in maps]
    (out/'maps.js').write_text('window.maps='+json.dumps(manifest,ensure_ascii=False)+';',encoding='utf8')
    for file in ('index.html','scene.js','viewer.js','style.css'):
        shutil.copyfile(HERE/file,out/file)
    print('Viewer:',out/'index.html')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--grid-dir',type=Path,required=True)
    parser.add_argument('--maps',nargs='+')
    parser.add_argument('--run',action='append',default=[],metavar='MAP[:LABEL]=CSV')
    parser.add_argument('--model',type=Path)
    parser.add_argument('--out',type=Path,required=True)
    export(parser.parse_args())
