"""Per-session evidence. Keep commands, observed resources and actual returns separate."""
import argparse
import csv
from collections import Counter
from pathlib import Path
import re


def analyze(data):
    out=Counter()
    for line in data.splitlines():
        if b' packs: ' in line:
            # Periodic scans can miss short-lived packs or see the same
            # entity again. Count detections separately from attempts.
            if b' walks onto a friendly supply pack ' in line:out['pickup_walk']+=1
            if b' leaves the pack (could not get onto it)' in line:out['pickup_timeout']+=1
            if b' leaves the pack (interrupted)' in line:out['pickup_interrupted']+=1
            if b' leaves the pack (pack gone)' in line:out['pickup_gone']+=1
            for name,key in ((b'/U_Ammobag,','ammo_box'),(b'/U_Medkit,','med_box'),
                             (b'/U_PortableAmmopack,','ammo_pack'),(b'/U_PortableMedicpack,','med_pack')):
                if name in line:out['detected_'+key]+=1
        if b' lane: redirect ' in line:out['guard_redirect']+=1
        if b' lanes: ' in line:
            name=line.split(b' lanes: ',1)[1].split(b' ',1)[0]
            if name in (b'high',b'rotate',b'descent',b'leap',b'landed'):
                out['movement_'+name.decode('ascii')]+=1
        if b'field: ' in line:
            s=line.split(b'field: ',1)[1].decode('ascii','ignore')
            kind=s.split(' ')[0]
            args=dict(re.findall(r'(\w+)=([-\w.]+)',s))
            out[kind]+=1
            if kind=='counter':
                out['counter_'+args['kind']+'_mask_'+args['mask']]+=1
            for name in ('grenade','kind','source','smoke','plan','voice','reached','result','style','reason',
                         'changed','history','hurt','contact'):
                if name in args:
                    out[kind+'_'+name+'_'+args[name]]+=1
            if kind=='escape_end' and float(args['moved'])>=3:
                out['escaped_3m']+=1
            if kind=='detour' and float(args['moved'])>=3:
                out['away_3m']+=1
            if kind in ('detour','followup') and float(args['forward'])>=2:
                out[kind+'_forward_2m']+=1
            if kind=='pace':
                out['smoke_'+args['smoke']+'_plan_'+args['plan']]+=1
            if kind=='followup':
                prefix='plan_'+args['plan']+'_'
                out[prefix+'progress']+=float(args['forward'])>=2
                out[prefix+'hurt']+=int(args['hurt'])
                out[prefix+'contact']+=int(args['contact'])
        if b' - Need medic' in line:out['medic_calls']+=1
        if b' - Need ammo' in line:out['ammo_calls']+=1
        if b'order: bot ' in line and b' brings ' in line:out['assigned']+=1
        if b'no bot nearby carries any' in line:out['unassigned']+=1
        if b'policy: defib_release ' in line:out['release_defib']+=1
        if b'policy: after_defib ' in line and b'deployed=0' in line and b'near=1' in line and b'same=1' in line:
            out['same_body']+=1
        if b'revive: ' in line and b' stops (' in line:
            reason=line.split(b' stops (',1)[1].split(b')')[0]
            out['stop_'+reason.decode('ascii','ignore')]+=1
        if b' is trapped at ' in line:out['trapped']+=1
    return dict(sorted(out.items()))


def segment(path,match):
    start,end=int(match['offset']),int(match['end'])
    token=match['start'].encode()+b' core: loaded generation'
    old=path.with_suffix('.old.log')
    for src in (path,old):
        if not src.exists():continue
        with src.open('rb') as stream:
            stream.seek(start)
            part=stream.read(end-start if end>=start else -1)
        if token not in part:continue
        if end<start:
            if src!=old:continue
            with path.open('rb') as stream:
                part+=stream.read(end)
        if part.count(b'core: loaded generation')!=1:
            raise ValueError("Ambiguous trial")
        return part
    raise ValueError('Trial log has rotated away')


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('log',type=Path)
    p.add_argument('folder',type=Path,nargs='*')
    args=p.parse_args()
    if not args.folder:
        print(analyze(args.log.read_bytes().rsplit(b'core: loaded generation',1)[-1]))
    for folder in args.folder:
        with (folder/'summary.csv').open(encoding='utf-8-sig') as f:
            for row in csv.DictReader(f):
                print(folder.name,row['map'],analyze(segment(args.log,row)))
