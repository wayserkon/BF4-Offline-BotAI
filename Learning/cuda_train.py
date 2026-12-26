"""Windows CUDA driver backend for the local training process only."""
import ctypes as ct
import os
from pathlib import Path
import sys
import numpy as np

I,F,U,P=ct.c_int,ct.c_float,ct.c_size_t,ct.c_void_p

def check(fn,*args):
    code=fn(*args)
    if code:
        raise RuntimeError(f"{fn.__name__} returned {code}")

class GPU:
    def __init__(self,kernel="trainer.cu",prefix=b""):
        folder=Path(sys.prefix)/"Lib/site-packages/nvidia/cuda_nvrtc/bin"
        self.search=os.add_dll_directory(str(folder))
        self.builtins=ct.WinDLL(str(folder/"nvrtc-builtins64_128.dll"))
        nv=ct.WinDLL(str(folder/"nvrtc64_120_0.dll"))
        source=prefix+b"\n"+Path(__file__).with_name(kernel).read_bytes()
        program=P()
        check(nv.nvrtcCreateProgram,ct.byref(program),source,kernel.encode('ascii'),0,None,None)
        try:
            args=(ct.c_char_p*2)(b"--gpu-architecture=compute_86",b"--std=c++14")
            status=nv.nvrtcCompileProgram(program,len(args),args)
            size=U()
            if status:
                check(nv.nvrtcGetProgramLogSize,program,ct.byref(size))
                msg=ct.create_string_buffer(size.value)
                check(nv.nvrtcGetProgramLog,program,msg)
                raise RuntimeError(msg.value.decode())
            check(nv.nvrtcGetPTXSize,program,ct.byref(size))
            code=ct.create_string_buffer(size.value)
            check(nv.nvrtcGetPTX,program,code)
        finally:
            check(nv.nvrtcDestroyProgram,ct.byref(program))
        d=self.d=ct.WinDLL("nvcuda.dll")
        self.ctx,self.module,self.grad,self.adam=P(),P(),P(),P()
        check(d.cuInit,0)
        dev=I()
        check(d.cuDeviceGet,ct.byref(dev),0)
        check(d.cuCtxCreate_v2,ct.byref(self.ctx),4,dev)
        check(d.cuModuleLoadData,ct.byref(self.module),code)
        check(d.cuModuleGetFunction,ct.byref(self.grad),self.module,b"gradients")
        check(d.cuModuleGetFunction,ct.byref(self.adam),self.module,b"optimize")
        self.buffers={}

    def close(self):
        check(self.d.cuCtxDestroy_v2,self.ctx)
        self.search.close()

    def store(self,key,values):
        a=np.ascontiguousarray(values,np.float32)
        if key not in self.buffers:
            addr=U()
            check(self.d.cuMemAlloc_v2,ct.byref(addr),U(a.nbytes))
            self.buffers[key]=addr,a.shape
        addr,shape=self.buffers[key]
        if shape!=a.shape:
            raise ValueError("Buffer shape changed")
        check(self.d.cuMemcpyHtoD_v2,addr,P(a.ctypes.data),U(a.nbytes))
        return addr

    def read(self,key):
        addr,shape=self.buffers[key]
        a=np.empty(shape,np.float32)
        check(self.d.cuMemcpyDtoH_v2,P(a.ctypes.data),addr,U(a.nbytes))
        if not np.isfinite(a).all():
            raise ArithmeticError("Nonfinite "+key)
        return a

    def launch(self,fn,width,*args):
        ptrs=(P*len(args))(*(ct.addressof(arg) for arg in args))
        check(self.d.cuLaunchKernel,fn,width,self.n,1,128,1,1,0,None,ptrs,None)

    def initialize(self,weights,params,batches):
        self.n=len(weights)
        self.batches=batches
        assert weights.shape==(self.n,2,212) and params.shape==(self.n,3)
        self.w=self.store('w',weights)
        self.m=self.store('m',np.zeros_like(weights))
        self.v=self.store('v',np.zeros_like(weights))
        self.p=self.store('p',params)
        self.g=self.store('grad',np.zeros((self.n,batches,2,212),np.float32))
        self.step=0

    def train(self,rows,rate):
        stride=self.batches*128
        assert rows.shape[1]==16 and len(rows)%stride==0
        batch=self.store('x',rows)
        for offset in range(0,len(rows)//128,self.batches):
            self.launch(self.grad,self.batches,self.w,batch,self.p,self.g,I(offset))
            self.step+=1
            self.launch(self.adam,4,self.w,self.m,self.v,self.g,I(self.batches),
                        F(rate),F(.002),F(1-.9**self.step),F(1-.999**self.step))
        check(self.d.cuCtxSynchronize)
