import tempfile
import unittest
from pathlib import Path
import sys

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parent))
from catalog import HEADER, TOKEN
from layers import grid, report


class ResearchChecks(unittest.TestCase):
    def test_fields(self):
        raw = b'0001207e    MobileSpawnComponentData 00001\r\n00009520  ParachuteSpawnDistance 100.0\r\n'
        self.assertEqual(TOKEN.findall(raw), [b'MobileSpawnComponentData',b'ParachuteSpawnDistance'])

    def test_nav(self):
        header=HEADER.pack(b'NAV5',b'test',0.,0.,2.,1,1,6)
        heights=np.asarray([42.,30.,27.,22.,10.,0.],dtype='<f4')
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/'nav.bin'
            path.write_bytes(header+heights.tobytes()+bytes([1,0,1,0,0,0])+bytes(12))
            name,step,nodes=grid(path)
            self.assertEqual((name,step),('test',2.))
            self.assertEqual(nodes[:,1].tolist(),[42.,27.])
            path.write_bytes(header)
            with self.assertRaises(ValueError):
                grid(path)

    def test_windows(self):
        t=np.arange(81)*.25
        a=2*np.pi*t/5
        rows=np.zeros((81,10))
        rows[:,0]=t
        rows[:,5]=2*np.cos(a)
        rows[:,7]=2*np.sin(a)
        rows[:,8]=a
        rows[:,9]=100
        exposure,results=report(rows)
        self.assertEqual(exposure,20.)
        self.assertEqual(len(results['loop']),1)
        self.assertEqual(results['loop'][0][0],20.)
        for col in (3,4,6,9):
            other=rows.copy()
            other[40,col]+=4
            self.assertFalse(report(other)[1]['loop'])
        self.assertFalse(report(np.delete(rows,40,axis=0))[1]['loop'])
        rows[:,5:8]=0
        results=report(rows)[1]
        self.assertFalse(results['loop'])
        self.assertEqual(results['idle'][0][0],20.)


if __name__=='__main__':
    unittest.main()
