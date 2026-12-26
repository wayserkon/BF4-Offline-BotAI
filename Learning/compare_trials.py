"""Generate a self-contained local comparison from the cached trial results."""
from pathlib import Path
import argparse
import csv
import json
import math

FIELDS=('active_windows_pct','multi_pct','per_min','top10_per_min','trapped',
        'bad','rescue_runs','at_body','released','same_body_returns','near_redeploys')

def load(folder):
    def read(file):
        with (folder/file).open(encoding='utf-8-sig',newline='') as f:
            return list(csv.DictReader(f))
    summary,field=read('summary.csv'),read('field.csv')
    if not summary or len(field)!=len(summary):
        raise ValueError(f'Incomplete trial in {folder}')
    result={}
    for match,row in zip(summary,field):
        name=match['map']
        if (name!=row['map'] or name in result or match['sec']!=row['seconds'] or
            match['mode']!='policy' or match['bots']!='60' or match['sec']!='300'):
            raise ValueError(f'Expected unique five-minute 30v30 policy trials in {folder}')
        for key in FIELDS:
            if key in match and match[key]!=row[key]:
                raise ValueError(f'Mismatched {name} {key}')
        values={key:float(row[key]) for key in FIELDS}
        if any(v<0 or not math.isfinite(v) for v in values.values()):
            raise ValueError(f'Invalid metric in {name}')
        result[name]=values
    return result

def render(folders,out,evidence=''):
    data={p.name:load(p) for p in folders}
    if len(data)<2 or len(data)!=len(folders):
        raise ValueError("Supply two or more distinct trial names")
    template=Path(__file__).with_name('comparison.template.html').read_text(encoding='utf-8')
    encoded=json.dumps(data,ensure_ascii=False,separators=(',',':')).replace('<',r'\u003c')
    out.write_text(template.replace('/*TRIALS*/{}',encoded).replace('<!--EVIDENCE-->',evidence),encoding='utf-8')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    parser.add_argument('folders',nargs='+',type=Path)
    args=parser.parse_args()
    render(args.folders,args.output)
