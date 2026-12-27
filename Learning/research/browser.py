"""Generate a self-contained, offline search page without embedding game files."""
import base64
import csv
import gzip
import json
import sqlite3
import sys
from pathlib import Path
from catalog import LINK, REV


def main(root):
    db=sqlite3.connect((root/'bf4.sqlite').resolve().as_uri()+'?mode=ro',uri=True)
    if db.execute('SELECT * FROM source').fetchone()!=(REV,1):
        raise ValueError('incomplete index')
    paths=[p for p, in db.execute('SELECT path FROM files ORDER BY id')]
    keys={i:name for i,name in db.execute('SELECT id,name FROM keys')}
    hits={}
    for k,f in db.execute('SELECT k,f FROM hits ORDER BY k,f'):
        hits.setdefault(keys[k],[]).append(f-1)
    topics=list(csv.reader(Path(__file__).with_name('topics.tsv').read_text(encoding='utf-8').splitlines(),delimiter='\t'))
    known=set(paths)
    for line in topics[1:]:
        line[-1]+='_offset_.txt'
        if line[-1] not in known:
            raise ValueError(line[-1])
    db.close()
    modes=list(csv.reader((root/'modes.tsv').read_text(encoding='utf-8-sig').splitlines(),delimiter='\t'))
    layer=root/'layers.json'
    data=dict(paths=paths,keys=hits,base=LINK,modes=modes,topics=topics,
              layers=json.loads(layer.read_text(encoding='utf-8')) if layer.is_file() else None)
    encoded=base64.b64encode(gzip.compress(json.dumps(data,separators=(',',':'),ensure_ascii=False)
                                           .encode(),compresslevel=4,mtime=0))
    html=Path(__file__).with_name('browser.template.html').read_bytes()
    (root/'BF4.html').write_bytes(html.replace(b'__PAYLOAD__',encoded))


if __name__=='__main__':
    main(Path(sys.argv[1]))
