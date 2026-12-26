import unittest,tempfile
from arena import *
from arena_real import extract

class TestArena(unittest.TestCase):
    def test_roles(self):
        from arena_posts import audit,adapt
        from roles import train
        w,report=train()
        self.assertGreater(report['learned'],report['uniform'])
        self.assertGreater(report['empty'],report['crowded'])
        d=b'00:00:00 v2Q 99 1 2 3 3 0 1 1'+b' 0'*14+b'\n'
        r=b'00:00:00 v2P 99 1 0 1 1 0 0 0 1 0\n'
        result,eligible=audit(d+r,w)
        self.assertEqual(result['roles']['enter']['reached'],1)
        self.assertIsNone(eligible)
        for invalid in [d+r+r,r,d+d,d.replace(b'3 0 1 1',b'3 0 2 1')+r]:
            with self.assertRaises(ValueError):audit(invalid,w)
        a=np.zeros((120,20));a[:,0]=np.repeat([1,2],60)
        a[:,3]=np.arange(120)%2;a[:,6]=1
        p=np.zeros((120,10));p[:,:2]=.5
        outcome=np.zeros((120,8));outcome[:,6]=a[:,3]
        self.assertIsNone(adapt([(a[:60],p[:60],outcome[:60])],w))
        self.assertGreater(adapt([(a,p,outcome)],w)[0,1],w[0,1])

    @unittest.skipUnless(os.environ.get('BF_ARENA_PROBE'),'requires local route sampler')
    def test_storeys(self):
        import struct
        # Two superimposed floors. Only the centre ramp can connect them.
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'test.bin'
            y=np.zeros((16,16,6),'<f4');y[:,:,0]=4
            flags=np.zeros(y.shape,'u1');flags[:,:,:2]=1
            edges=flags*0;edges[8,1:13,:2]=17
            def run(layer):
                path.write_bytes(struct.pack('<I32s3f3i',0x3556414e,b'test',0,0,2,16,16,6)+
                                 y.tobytes()+flags.tobytes()+edges.tobytes()+bytes(y.size))
                row=struct.pack('<iii',(8*16+2)*6+layer,1,0)
                data=subprocess.check_output([os.environ['BF_ARENA_PROBE'],str(path)],input=row)
                return struct.unpack('<ff',data)
            self.assertEqual(run(1),(0.,0.))
            self.assertEqual(run(0),(0.,0.))
            flags[8,1:8,0]=0
            flags[8,8:13,1]=0
            y[8,3:8,1]=np.arange(1,6)*.7
            self.assertGreater(run(1)[0],.48)
            edges[8,4,1]=1
            self.assertEqual(run(1),(0.,0.))

    def test_mirror(self):
        w=sym(np.random.default_rng(0).normal(size=903))
        x=np.random.default_rng(2).random((1024,32))
        x[:,16]=3+4*np.arange(len(x))%128
        y=x.copy();y[:,[10,11,14,15]]=x[:,[11,10,15,14]]
        mask=x[:,16].astype(int)
        y[:,16]=(mask&115)|((mask&4)<<1)|((mask&8)>>1)
        np.testing.assert_allclose(policy(x,w),policy(y,w)[:,[0,1,3,2,4,5,6]],atol=1e-6)
        self.assertTrue(np.all(policy(x,w)[mask&4==0,2]==0))

    def test_checkpoint(self):
        with tempfile.TemporaryDirectory() as folder:
            path=Path(folder)/'a.npz'
            s=restore(path,'a');s['round']=2
            save(path,s)
            r=restore(path,'a')
            for k in s:np.testing.assert_array_equal(s[k],r[k])
            with self.assertRaises(ValueError):restore(path,'b')

    def test_pairs(self):
        r=b'00:00:00 v2R 30 2 360 1 2 0 0 0 0 0 0 1 0\n'
        d=b'00:00:00 v2D 30 2 4 1 3 0 0.5'+b' 0'*20+b'\n'
        w=np.zeros(SIZE)
        self.assertEqual(extract(d+r,w)[0].shape,(1,32))
        for bad in (r,d+r+r,d,d+d+r,d.replace(b'0.5',b'0.4')+r,
                    d.replace(b'3 0 ',b'3 0.5 ')+r,d.replace(b'3 0 ',b'131 0 ')+r):
            with self.assertRaises(ValueError):extract(bad,w)

    @unittest.skipUnless(os.environ.get('BF_ARENA_ZIG'),'requires Zig')
    def test_native(self):
        import ctypes as c
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            src=root/'choose.c'
            src.write_text('#include "arena.h"\n__declspec(dllexport) int choose('
                           'float *w,float *x,int mask,float u,float *p){'
                           'return v2_choose(w,x,mask,u,p);}',encoding='ascii')
            dll=root/'choose.dll'
            subprocess.run([os.environ['BF_ARENA_ZIG'],'cc','-shared','-O2','-I',
                           str(Path(__file__).resolve().parents[1]/'BotPolicy'),
                           str(src),'-o',str(dll)],check=True,cwd=root)
            lib=c.CDLL(str(dll))
            try:
                vec=np.ctypeslib.ndpointer(dtype=np.float32,ndim=1,flags='C_CONTIGUOUS')
                lib.choose.argtypes=[vec,vec,c.c_int,c.c_float,vec]
                rng=np.random.default_rng(173)
                x=rng.random((2048,32),dtype='f')
                x[:,16]=rng.integers(1,128,len(x))
                w=initial();p=np.empty((len(x),7),'f')
                q=policy(x,w)
                for row,dst,expected in zip(x,p,q):
                    u=rng.random(dtype='f')
                    a=lib.choose(w,inputs(row),int(row[16]),u,dst)
                    self.assertEqual(a,np.searchsorted(expected.cumsum(),u,side='right'))
                np.testing.assert_allclose(p,q,atol=2e-6)
                self.assertEqual(lib.choose(w,x[0],0,.5,p[0]),-1)
            finally:
                import _ctypes
                _ctypes.FreeLibrary(lib._handle)

    @unittest.skipUnless(os.name=='nt' and os.environ.get('BF_ARENA_TEST')=='1','requires NVRTC')
    def test_cuda(self):
        g=Arena(128)
        try:
            w=initial()
            def play():return g.play('test',random_maps(),w,w,114)
            data=play();np.testing.assert_array_equal(play(),data)
            x,adv,_=advantage(data)
            p=validate(x,w)
            self.assertAlmostEqual(float(adv.mean()),0,places=5)
            state=dict(w=w,m=np.zeros_like(w),v=np.zeros_like(w),updates=0)
            g.update(state,x,adv,.0001,epochs=1)
            self.assertEqual(state['updates'],1)
            a=x[:,17].astype(int);r=np.arange(len(x))
            # Numerical comparison of the raw first Adam moment to CPU backprop.
            h=np.tanh(inputs(x)@w[:640].reshape(20,32)+w[640:672])
            log=np.log(np.maximum(p,1e-9))
            z=(np.eye(7)[a]-p)*adv[:,None]-.075*p*(log-(p*log).sum(1,keepdims=True))
            dz=(z@w[672:896].reshape(32,7).T)*(1-h*h)
            grad=np.concatenate(((inputs(x).T@dz).ravel(),dz.sum(0),(h.T@z).ravel(),z.sum(0)))/len(x)
            np.testing.assert_allclose(state['m']*10,grad,atol=1e-6)
            self.assertGreater(((policy(x,state['w'])[r,a]/p[r,a]-1)*adv).mean(),0)
        finally:g.close()

if __name__=='__main__':unittest.main()
