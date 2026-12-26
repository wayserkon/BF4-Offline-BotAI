import unittest
from spatial import init,np,predict,gradient,episode,N,K,train
from spatial_real import extract,fit

class SpatialTest(unittest.TestCase):
    def test_locations_not_slots(self):
        rng=np.random.default_rng(13)
        x=rng.uniform(-1,1,(56,K,N))
        order=rng.permutation(K)
        np.testing.assert_allclose(predict(x[:,order],init())[0],predict(x,init())[0][:,order])
        x[:]=x[:,:1]
        np.testing.assert_allclose(predict(x,init())[0],1/K)

    def test_gradient(self):
        rng=np.random.default_rng(9)
        w=init().astype(float)
        x=rng.uniform(-1,1,(31,K,N));a=rng.integers(K,size=31);v=rng.normal(size=31)
        def score(q):
            p,_=predict(x,q)
            return (np.log(p[np.arange(len(p)),a])*v-.018*(p*np.log(p)).sum(1)).mean()
        g=gradient(x,w,a,v)
        for k in [0,44,383,384,400,408,431]:
            epsilon=w*0;epsilon[k]=1e-5
            self.assertAlmostEqual((score(w+epsilon)-score(w-epsilon))/2e-5,g[k],places=6)

    def test_seed(self):
        w=init()
        d,a=episode(w,w,147,24)
        e,b=episode(w,w,147,24)
        np.testing.assert_array_equal(a,b)
        for x,y in zip(d,e):np.testing.assert_array_equal(x,y)

    def test_server(self):
        d=b'00:00:00 spD 1 2 1 0 .08333333 1 0\n'
        r=b'00:00:00 spR 1 2 360 1 0 0 0 0 0 0\n'
        x=b''.join(b'00:00:00 spX 1 2 %d'%j+b' 0'*16+b'\n' for j in range(12))
        data=extract(d+x+r,init())
        self.assertIsNone(fit(*data[:3],init()))
        for bad in [d+x+x+r,d+r,r,d+x+r+r,d.replace(b'.08333333',b'.25')+x+r]:
            with self.assertRaises((ValueError,KeyError)):extract(bad,init())

    def test_no_destination_bonus(self):
        (x,a,_),_=episode(init(),init(),245,55)
        rng=np.random.default_rng(88)
        info=np.zeros((len(x),5));info[:,0]=1+np.arange(len(x))%2;info[:,1]=a
        r=rng.random((len(x),8))
        w,_=fit(x,info,r,init())
        info[:,3:]=rng.normal(size=(len(x),2))
        r[:,[1,4]]=0
        alt,_=fit(x,info,r,init())
        np.testing.assert_array_equal(w,alt)

if __name__=='__main__':unittest.main()
