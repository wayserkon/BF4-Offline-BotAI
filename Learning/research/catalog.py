"""Build the local BF4 reference index. Reads a pinned text-only EBX dump and local map lists."""
import argparse
import collections
import json
import re
import sqlite3
import struct
import subprocess
from pathlib import Path
from urllib.parse import quote

REV = '4e19b479df7294c70744fedf762575bdef9c6db8'
LINK = 'https://github.com/GreyDynamics/BF4_EBX/blob/'+REV+'/'
ROOT = Path(__file__).resolve().parents[2]
TOKEN = re.compile(rb'(?m)^[0-9a-fA-F]{8}[ \t]+([a-zA-Z_][a-zA-Z_0-9]{1,105})\b')
HEADER = struct.Struct('<4s32sfffiii')


def tree(repo):
    result = subprocess.check_output(['git','-C',str(repo),'ls-tree','-rz',REV])
    for row in result.rstrip(b'\0').split(b'\0'):
        info, name = row.split(b'\t',1)
        yield name.decode(), info.split()[2].decode()


def build(repo, out):
    paths = list(tree(repo))
    cache = out/'bf4.sqlite'
    if cache.exists():
        raise FileExistsError(cache)
    db = sqlite3.connect(cache)
    db.executescript("""
        CREATE TABLE files(id INTEGER PRIMARY KEY,path TEXT UNIQUE,oid TEXT,size INTEGER);
        CREATE TABLE keys(id INTEGER PRIMARY KEY,name TEXT COLLATE NOCASE);
        CREATE TABLE hits(k INTEGER,f INTEGER);
        CREATE TABLE source(rev TEXT,complete INTEGER);
    """)
    db.execute('INSERT INTO source VALUES(?,0)',(REV,))
    db.commit()
    tokens = {}
    # Put requests in a file to avoid duplex pipe deadlock on Windows.
    with (out/'requests.txt').open('w+b') as requests:
        for path, oid in paths:
            requests.write((oid+'\n').encode())
        requests.seek(0)
        with subprocess.Popen(['git','-C',str(repo),'cat-file','--batch'],
                              stdin=requests,stdout=subprocess.PIPE) as proc:
            for fid,(path,oid) in enumerate(paths,1):
                head = proc.stdout.readline().split()
                if head[:2] != [oid.encode(), b'blob']:
                    raise RuntimeError(path)
                size = int(head[2])
                raw = proc.stdout.read(size)
                if len(raw)!=size or proc.stdout.read(1)!=b'\n':
                    raise EOFError(path)
                db.execute('INSERT INTO files VALUES(?,?,?,?)',(fid,path,oid,size))
                if path.lower().endswith('_offset_.txt'):
                    keys = sorted(set(TOKEN.findall(raw)))
                    db.executemany('INSERT INTO hits VALUES(?,?)',
                                   ((tokens.setdefault(k,len(tokens)+1),fid) for k in keys))
                if fid%5000==0:
                    print(fid,len(tokens),flush=True)
            if proc.wait():
                raise RuntimeError('git cat-file failed')
    db.executemany('INSERT INTO keys VALUES(?,?)',((v,k.decode()) for k,v in tokens.items()))
    db.execute('CREATE INDEX by_key ON hits(k,f)')
    db.execute('CREATE INDEX by_name ON keys(name)')
    db.execute('UPDATE source SET complete=1')
    db.commit()
    print(db.execute('SELECT count(*),sum(size) FROM files').fetchone(), len(tokens),
          db.execute('SELECT count(*) FROM hits').fetchone()[0])
    db.close()
    (out/'requests.txt').unlink()


def match(db, term, directory='', cap=25):
    if db.execute('SELECT rev,complete FROM source').fetchone()!=(REV,1):
        raise RuntimeError('wrong revision or incomplete index')
    query = ('SELECT path FROM files WHERE path LIKE ? AND id IN '
             '(SELECT f FROM hits JOIN keys ON keys.id=hits.k WHERE keys.name=?) ORDER BY path LIMIT ?')
    return [r[0] for r in db.execute(query,('%'+directory+'%',term,cap))]


def matrix(game, repo, out):
    paths = [x for x,_ in tree(repo)]
    choices = (ROOT/'OfflineLauncher'/'Maps.cs').read_text(encoding='utf-8-sig')
    catalog = {(k,'AirSuperiority0' if air else 'ConquestLarge0'):label
               for k,label,air in re.findall(r'new BattleMap\("([^"]+)","([^"]+)"(,Air)?\)',choices)}
    ver = game/'version.json'
    build_id = str(json.loads(ver.read_text(encoding='utf-8-sig'))['build']) if ver.exists() else ''
    server = game/'OfflineAI'/'Server'
    config = json.loads((game/'Server'/'builtLevels.json').read_text(encoding='utf-8-sig'))
    counts = collections.Counter()
    data = []
    for item in sorted(config['Results'],key=lambda r:r['Level']):
        path = item['Level']
        prefix, name = path.rsplit('/',1)
        assets = [p for p in paths if p.lower().startswith(prefix.lower()+'/')]
        modes = sorted({m for c in item['Categories'] if c['Category']=='GameMode' for m in c['Mode']})
        sources = []
        for d in [game]+sorted((game/'Update').glob('*')):
            base = d/'Data'/'Win32'/path
            if all(base.with_suffix(ext).is_file() for ext in ['.toc','.sb']):
                sources.append('Base' if d==game else d.name)
        for mode in modes:
            counts[mode]+=1
            label = catalog.get((name,mode))
            key = name+'_'+mode
            hidden = build_id=='179857' and name in ('XP5_Night_01','XP7_Valley')
            nav = server/('BotMod_nav5_'+key+'.bin')
            nodes = 0
            if nav.is_file():
                with nav.open('rb') as fp:
                    magic,_,_,_,cell,w,h,layers = HEADER.unpack(fp.read(HEADER.size))
                    n=w*h*layers
                    if magic==b'NAV5' and nav.stat().st_size==HEADER.size+n*7 and cell>0 and n>0:
                        fp.seek(HEADER.size+n*4)
                        nodes=sum(b&1 for b in fp.read(n))
            def norm(s):
                return re.sub('[^a-z0-9]','',s.lower())
            k = norm(mode)
            family = k.rstrip('0123456789')
            cand = [p for p in assets if norm(p[len(prefix):]).startswith(k)]
            family_paths = [p for p in assets if norm(p[len(prefix):]).startswith(family)]
            status = '同名前缀' if cand else '同族线索' if family_paths else '未匹配'
            if not cand:
                cand = family_paths
            evidence = min(cand,key=lambda p:(len(p),p),default='')
            state = ('未列入' if not label else '版本过滤' if hidden else
                     '战术 / 原版' if mode=='ConquestLarge0' else '原版')
            data.append([name,mode,state,'+'.join(sources) or '未检出',str(nodes or '—'),
                         status,LINK+quote(evidence) if evidence else ''])
    with (out/'modes.tsv').open('w',encoding='utf-8-sig',newline='') as f:
        f.write('地图\t模式\t启动器\t本机成对 TOC+SB\tNAV5 可走节点\tEBX 路径证据\t示例\n')
        for row in data:
            f.write('\t'.join(row)+'\n')
    print(build_id,len(config['Results']),len(data),len(counts),dict(counts))
    print(collections.Counter(row[2] for row in data),collections.Counter(row[3] for row in data),
          collections.Counter(row[5] for row in data))


def main():
    a=argparse.ArgumentParser()
    a.add_argument('out',type=Path)
    a.add_argument('--repo',type=Path)
    a.add_argument('--build',action='store_true')
    a.add_argument('--game',type=Path)
    a.add_argument('--key')
    a.add_argument('--lines',action='store_true',help='Read matching lines from a local no-checkout clone')
    a.add_argument('--path',default='')
    a.add_argument('--limit',type=int,default=25)
    args=a.parse_args()
    args.out.mkdir(exist_ok=True,parents=True)
    if args.game:
        matrix(args.game,args.repo,args.out)
    if args.build:
        build(args.repo,args.out)
    if args.lines and (not args.key or not args.repo):
        a.error('--lines requires --key and --repo')
    if args.key or args.path:
        db=sqlite3.connect((args.out/'bf4.sqlite').resolve().as_uri()+'?mode=ro',uri=True)
        results=match(db,args.key,args.path,args.limit) if args.key else [
            r[0] for r in db.execute('SELECT path FROM files WHERE path LIKE ? ORDER BY path LIMIT ?',
                                    ('%'+args.path+'%',args.limit))]
        for path in results:
            print(path,LINK+quote(path),sep='\n')
            if args.lines:
                raw=subprocess.check_output(['git','-C',str(args.repo),'show',REV+':'+path])
                for number,line in enumerate(raw.splitlines(),1):
                    token=TOKEN.match(line)
                    if token and token[1].decode().lower()==args.key.lower():
                        print(number,line.decode('utf-8','replace')[:200])
        db.close()


if __name__=='__main__':
    main()
