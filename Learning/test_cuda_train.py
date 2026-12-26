"""Cross-check the trainer against the existing CPU backprop implementation."""
from network import Net,np,rng,softmax
from cuda_train import GPU

def flat(model):
    return np.concatenate([w.ravel() for w in model.w])

def verify():
    models=[(Net(),Net()) for _ in range(3)]
    weights=np.asarray([[flat(p),flat(q)] for p,q in models])
    params=rng.uniform(.05,.6,(3,3))
    gpu=GPU()
    try:
        gpu.initialize(weights,params,4)
        for jump in range(5):
            data=rng.normal(size=(2048,16)).astype(np.float32)
            data[:,8:12]=softmax(data[:,8:12])
            gpu.train(data,.001)
            for group in np.split(data.astype(np.float64),4):
                x,demo,u=group[:,:8],group[:,8:12],group[:,12:]
                for (policy,judge),(adv,temp,imitate) in zip(models,params):
                    pi=softmax(policy.forward(x))
                    z=judge.forward(x)
                    judge.update((demo+pi)/(1+np.exp(-z))-demo,.002)
                    reward=u-adv*np.logaddexp(0,-z)-temp*np.log(pi+1e-9)
                    policy.update(imitate*(pi-demo)-pi*(reward-(pi*reward).sum(1,keepdims=True)),.001)
        current=np.asarray([[flat(p),flat(q)] for p,q in models])
        error=abs(gpu.read("w")-current).max()
        print("CUDA vs CPU: 3 pairs, 20 steps, max abs error",error)
        assert error<1e-5
    finally:
        gpu.close()

if __name__=='__main__':
    verify()
