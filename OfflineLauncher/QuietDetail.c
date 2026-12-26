/* A separate, quiet, band-limited return for the offline game's render stream.
   Process loopback only. No microphone, file recording or system mixer edits. */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <mmsystem.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <stdio.h>
#include <math.h>

static HANDLE completed;
static IAudioClient *audio;
static HRESULT status=E_FAIL;
static const GUID agile={0x94ea2b94,0xe9cc,0x49e0,{0xc0,0xff,0xee,0x64,0xca,0x8f,0x5b,0x90}};
typedef IActivateAudioInterfaceCompletionHandler Callback;
static HRESULT WINAPI query(Callback *self,REFIID iid,void **out){
    *out=NULL;
    if(!IsEqualIID(iid,&IID_IUnknown) && !IsEqualIID(iid,&IID_IActivateAudioInterfaceCompletionHandler)
       && !IsEqualIID(iid,&agile))return E_NOINTERFACE;
    *out=self;return S_OK;
}
static ULONG WINAPI lifetime(Callback *self){(void)self;return 1;}
static HRESULT WINAPI finish(Callback *self,IActivateAudioInterfaceAsyncOperation *op){
    (void)self;
    IUnknown *result=NULL;HRESULT hr=E_FAIL;
    status=IActivateAudioInterfaceAsyncOperation_GetActivateResult(op,&hr,&result);
    if(SUCCEEDED(status))status=hr;
    if(SUCCEEDED(status) && result)
        status=IUnknown_QueryInterface(result,&IID_IAudioClient,(void **)&audio);
    if(result)IUnknown_Release(result);
    SetEvent(completed);
    return S_OK;
}
static IActivateAudioInterfaceCompletionHandlerVtbl callbacks={query,lifetime,lifetime,finish};
static Callback callback={&callbacks};
typedef HRESULT (WINAPI *Activate)(LPCWSTR,REFIID,PROPVARIANT*,Callback*,IActivateAudioInterfaceAsyncOperation**);
static int open_stream(DWORD pid){
    HMODULE api=LoadLibraryW(L"Mmdevapi.dll");
    Activate activate=api?(Activate)GetProcAddress(api,"ActivateAudioInterfaceAsync"):NULL;
    if(!activate)return 1;
    DWORD params[]={1,pid,0};
    PROPVARIANT opt={0};opt.vt=VT_BLOB;opt.blob.cbSize=sizeof params;opt.blob.pBlobData=(BYTE*)params;
    IActivateAudioInterfaceAsyncOperation *operation=NULL;
    completed=CreateEventW(NULL,FALSE,FALSE,NULL);
    status=activate(L"VAD\\Process_Loopback",&IID_IAudioClient,&opt,&callback,&operation);
    if(FAILED(status) || WaitForSingleObject(completed,4500)!=WAIT_OBJECT_0)return 2;
    IActivateAudioInterfaceAsyncOperation_Release(operation);
    CloseHandle(completed);
    return FAILED(status)||!audio?3:0;
}
typedef struct {float bass[2],band[2],envelope,gain;} Filter;
static void process(Filter *s,const short *in,short *out,unsigned frames,int level){
    float level_gain=level==1?.31f:level==2?.54f:level==3?.82f:0;
    float peak=0;
    for(unsigned j=0;j<frames*2;++j)peak=fmaxf(peak,fabsf((float)in[j]));
    if(peak>s->envelope)s->envelope=peak;
    if(peak>5400)s->gain=0;
    for(unsigned j=0;j<frames;++j){
        s->envelope*=.99986f;
        float desired=(s->envelope<40 || s->envelope>=5400)?0:
            level_gain*fminf(1.f,(5400.f-s->envelope)/3400.f);
        s->gain+=(desired-s->gain)*(desired>s->gain?.002f:.02f);
        for(int k=0;k<2;++k) {
            float sample=in[2*j+k];
            s->bass[k]+=.021f*(sample-s->bass[k]);
            s->band[k]+=.346f*(sample-s->bass[k]-s->band[k]);
            out[2*j+k]=(short)fminf(2200,fmaxf(-2200,s->band[k]*s->gain));
        }
    }
}
static int dsp_test(void){
    Filter f={0};short input[960],out[960];
    int previous=0;
    for(int k=0;k<=3;k++){
        int peak=0;
        for(int i=0;i<960;++i)input[i]=(short)(1000*sin((i/2)*.13));
        for(int b=0;b<5;++b)process(&f,input,out,480,k);
        for(int i=0;i<960;++i)peak=max(peak,abs((int)out[i]));
        if(k?peak<=previous:peak!=0)return 1;
        previous=peak;
    }
    input[88]=19000;process(&f,input,out,480,3);
    for(int i=0;i<960;++i)if(out[i])return 2;
    return 0;
}
static short data[5][4096];
static WAVEHDR headers[5];
int main(int argc,char **argv){
    int test=argc==2 && !strcmp(argv[1],"--probe");
    if(!test && argc!=4)return 10;
    if(dsp_test())return 11;
    DWORD pid=test?GetCurrentProcessId():strtoul(argv[1],NULL,10);
    int level=test?1:atoi(argv[2]);
    if(!pid || level<1 || level>3)return 12;
    HANDLE parent=test?NULL:OpenProcess(SYNCHRONIZE,FALSE,strtoul(argv[3],NULL,10));
    if(!test && !parent)return 13;
    CoInitializeEx(NULL,COINIT_MULTITHREADED);
    int rc=open_stream(pid);
    WAVEFORMATEX format={WAVE_FORMAT_PCM,2,48000,192000,4,16,0};
    IAudioCaptureClient *reader=NULL;
    if(!rc) {
        status=IAudioClient_Initialize(audio,AUDCLNT_SHAREMODE_SHARED,
             AUDCLNT_STREAMFLAGS_LOOPBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_EVENTCALLBACK,
             1000000,0,&format,NULL);
        if(FAILED(status))rc=4;
    }
    HANDLE event=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(!rc && (FAILED(status=IAudioClient_SetEventHandle(audio,event)) ||
       FAILED(status=IAudioClient_GetService(audio,&IID_IAudioCaptureClient,(void **)&reader))))rc=5;
    HWAVEOUT sink=NULL;
    if(!rc && waveOutOpen(&sink,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR)rc=6;
    if(!rc && FAILED(status=IAudioClient_Start(audio)))rc=7;
    if(test)printf("DSP passed, audio path rc=%d hr=%08lx\n",rc,(unsigned long)status);
    if(!test && !rc){
        Filter f={0}; HANDLE events[]={parent,event};
        unsigned idx=0; int active=0;
        for(;;){
            DWORD result=WaitForMultipleObjects(2,events,FALSE,350);
            if(result==WAIT_OBJECT_0 || result==WAIT_FAILED)break;
            DWORD foreground=0; GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
            if(foreground!=pid && active){waveOutReset(sink);active=0;f=(Filter){0};}
            if(result!=WAIT_OBJECT_0+1)continue;
            UINT32 size=0;
            for(;;){
                if(FAILED(IAudioCaptureClient_GetNextPacketSize(reader,&size))){rc=8;break;}
                if(!size)break;
                BYTE *raw=NULL; UINT32 n=0; DWORD flags=0;
                if(FAILED(IAudioCaptureClient_GetBuffer(reader,&raw,&n,&flags,NULL,NULL))){rc=9;break;}
                WAVEHDR *w=&headers[idx];
                if(foreground==pid && n>0 && n<=2048 && raw && !(flags&AUDCLNT_BUFFERFLAGS_SILENT)
                   && !(w->dwFlags&WHDR_INQUEUE)){
                    if(w->dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(sink,w,sizeof *w);
                    process(&f,(short*)raw,data[idx],n,level);
                    *w=(WAVEHDR){0};w->lpData=(char*)data[idx];w->dwBufferLength=4*n;
                    if(!waveOutPrepareHeader(sink,w,sizeof *w) && !waveOutWrite(sink,w,sizeof *w)){
                        idx=(idx+1)%5;active=1;
                    }
                }
                IAudioCaptureClient_ReleaseBuffer(reader,n);
            }
            if(rc)break;
        }
    }
    if(audio)IAudioClient_Stop(audio);
    if(sink){
        waveOutReset(sink);
        for(int i=0;i<5;i++)if(headers[i].dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(sink,&headers[i],sizeof(WAVEHDR));
        waveOutClose(sink);
    }
    if(reader)IAudioCaptureClient_Release(reader);
    if(audio)IAudioClient_Release(audio);
    CloseHandle(event);if(parent)CloseHandle(parent);
    CoUninitialize();
    return rc;
}
