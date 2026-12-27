"""Minimal synthetic NAV5, export and replay fixtures. No BF4 files used."""
import argparse
import base64
import json
from pathlib import Path
import tempfile
import unittest

import numpy as np

if __package__:
    from .grid import HEADER, load_grid
    from .viewer import export, evidence, read_run, render_grid, early_vaults
else:
    from grid import HEADER, load_grid
    from viewer import export, evidence, read_run, render_grid, early_vaults


class GridTests(unittest.TestCase):
    def setUp(self):
        root = tempfile.TemporaryDirectory()
        self.addCleanup(root.cleanup)
        self.folder = Path(root.name)
        self.file = self.folder/'BotMod_nav5_Test_ConquestLarge0.bin'
        height = np.zeros(24, dtype='<f4')
        flags = np.zeros(24, dtype=np.uint8)
        edges = np.zeros_like(flags)
        height[[0,1,6,7,12,18]] = [1,5,1.5,5,1,1]
        flags[[0,1,6,7,12,18]] = [1,1,1,1,3,1]
        edges[0] = 1 | 4
        edges[1] = 1 | 2
        edges[6] = 8  # Diagonal with no open cardinal edges.
        self.file.write_bytes(HEADER.pack(b'NAV5', b'Test_ConquestLarge0', -3, 4, 2, 2, 2, 6)
                              +height.tobytes()+flags.tobytes()+edges.tobytes()+bytes(24))
        self.csv = self.folder/'trace.csv'
        self.header = 'sec,count,slot,life,team,x,y,z,yaw,hp,tx,ty,tz,wx,wy,wz,hit,hx,hy,hz,sx,sz,end\n'
        self.row = '0,2,0,1,1,-3,1,4,0,100,-1,1.5,4,-1,1.5,4,0,nan,nan,nan,-1,4,1\n'

    def test_projection_and_directed_edges(self):
        g = load_grid(self.file)
        self.assertEqual(g.ids.tolist(), [0,1,6,7,18])
        self.assertEqual(g.nearest([[-3,1,4],[-3,5,4],[-3,3,4],[-3,1,6],
                                    [np.nan,0,0],[1e15,5,4]], radius=.6).tolist(), [0,1,-1,-1,-1,-1])
        self.assertEqual(g.neighbors[0,0], 2)
        self.assertEqual(g.neighbors[1,0], 3)
        self.assertEqual((g.neighbors>=0).sum(), 2)
        body = render_grid(g,None,[])
        links = np.frombuffer(base64.b64decode(body['links']), '<i2').reshape(-1,8)
        restored = np.where(links,links+np.arange(len(links))[:,None],-1)
        np.testing.assert_array_equal(restored,g.neighbors)
        with self.assertRaises(ValueError):
            render_grid(g,None,[dict(map=g.name,baseline=[0,2],learned=[2,0])])

    def test_bad_file(self):
        self.file.write_bytes(self.file.read_bytes()[:-1])
        with self.assertRaises(ValueError):
            load_grid(self.file)

    def test_record(self):
        self.csv.write_text(self.header+self.row)
        run = read_run(self.csv,'Test')
        bot = run['frames'][0][1][0]
        self.assertEqual(bot[14:18],[0,None,None,None])
        self.assertEqual(bot[30:32],[-1,4])
        self.csv.write_text(self.header+self.row[:-2]+'0\n')
        with self.assertRaisesRegex(ValueError, 'incomplete final'):
            read_run(self.csv,'Test')
        self.csv.with_suffix('.map').write_text('Other_ConquestLarge0')
        with self.assertRaisesRegex(ValueError,'Wrong map'):
            read_run(self.csv,'Test')

    def test_evidence(self):
        b = [0,1,1,-3,1,4,0,100,2,1,4]
        bots = [b,[1,1,1,-3,5,4,0,100],[2,1,2,-3,1,4,0,100],[3,1,1,-2,1,4,0,100]]
        other = b[:8]+[8,1,4,None,None,None,1]
        frames = [[0,bots,[]],[.25,[other],[]],[.5,[other],[]]]
        self.assertEqual(evidence(frames,0,0,.25),dict(peak=1,samples=1,hits=1,changes=1))

    def test_layered_record_and_interrupted_vault(self):
        header = self.header.replace('sz,end', 'sz,rawx,rawz,fine,vault,decision,lipvault,end')
        self.csv.write_text(header+self.row[:-2]+'7,3,2,1,8,1,1\n')
        run = read_run(self.csv,'Test')
        bot = run['frames'][0][1][0]
        self.assertEqual((bot[32],bot[34],bot[39],bot[42],bot[47],bot[50]), (7,3,2,1,8,1))
        self.assertIsNone(run['vaults'][0]['net'])
        frames=[]
        for j in range(21):
            b=bot.copy()
            b[3]+=j*.5
            b[50]=int(j<3)
            frames.append([j/4,[b],[]])
        events=early_vaults(frames)
        self.assertEqual(len(events),1)
        self.assertEqual(events[0]['net'],10)
        frames[15][1][0][1]+=1
        self.assertIsNone(early_vaults(frames)[0]['net'])
        self.assertIsNone(early_vaults(frames[:8]+frames[9:])[0]['net'])

    def test_site(self):
        self.csv.write_text(self.header+self.row)
        out = self.folder/'site'
        args = argparse.Namespace(grid_dir=self.folder,maps=None,out=out,model=None,run=['Test='+str(self.csv),'Test:脱困复测='+str(self.csv)])
        export(args)
        self.assertTrue((out/'index.html').exists())
        cfg = json.loads((out/'maps.js').read_text(encoding='utf8').split('=',1)[1].rstrip(';'))
        self.assertEqual(cfg[0]['runs'][0]['file'],'Test-run0.js')
        self.assertEqual([r['label'] for r in cfg[0]['runs']], ['', '脱困复测'])
        self.assertNotIn(str(self.folder), json.dumps(cfg, ensure_ascii=False))
        self.assertNotIn('NaN',(out/'Test-run0.js').read_text())
        args.out = self.folder
        with self.assertRaisesRegex(ValueError,'new output directory'):
            export(args)


if __name__=='__main__':
    unittest.main()
