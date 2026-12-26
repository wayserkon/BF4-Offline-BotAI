"""Freeze two anonymous histograms from a fixed, bot-only evaluation set."""
from pathlib import Path
from collections import Counter
import re
import csv
import argparse

def extract(log,summary):
    with log.open('rb') as stream, summary.open(encoding='utf-8-sig') as f:
        for row in csv.DictReader(f):
            start=int(row['offset'])
            stream.seek(start)
            text=stream.read(int(row['end'])-start)
            if b'vs_player=1' in text or b'policy: player hit' in text:
                raise ValueError("Only use bot trials")
            pair=Counter((min(int(s),4),min(int(l),3))
                         for s,l in re.findall(rb'policy: duel .*?support=(\d+) lane=(\d+)',text))
            ranges=Counter(min(11,int(d//5)) for d in map(float,re.findall(rb'policy: trigger .*?range=([\d.]+)',text))
                           if 3<=d<=60)
            if not pair or not ranges or any(c>s for s,c in pair):
                raise ValueError("Missing observations")
            yield row['map'],pair,ranges

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('log',type=Path)
    p.add_argument('summary',type=Path)
    p.add_argument('output',type=Path)
    args=p.parse_args()
    rows=list(extract(args.log,args.summary))
    with args.output.open('x',newline='',encoding='ascii') as f:
        writer=csv.writer(f,delimiter='\t',lineterminator='\n')
        writer.writerow(['map','distribution','value','count'])
        for level,pairs,ranges in rows:
            for (s,c),n in sorted(pairs.items()):
                writer.writerow([level,'allies',4*s+c,n])
            for i,n in sorted(ranges.items()):
                writer.writerow([level,'distance',i,n])
