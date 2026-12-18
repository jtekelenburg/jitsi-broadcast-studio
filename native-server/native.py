"""Native C++ engine binding. Python is control-plane orchestration only."""
import ctypes as C, json
from pathlib import Path

P=C.c_void_p; S=C.c_char_p; I=C.c_int; N=C.c_size_t
ADD=C.CFUNCTYPE(I,P,S); VIDEO=C.CFUNCTYPE(I,P,S,P,N); AUDIO=C.CFUNCTYPE(I,P,S,P,N)
class ReceiverHost(C.Structure):
    _fields_=[('abi_version',C.c_uint32),('engine',P),('width',I),('height',I),('add',ADD),('remove',ADD),('video',VIDEO),('audio',AUDIO)]

class Engine:
    def __init__(self,library,width=1280,height=720):
        self.lib=C.CDLL(str(Path(library).resolve())); self.w=width;self.h=height
        for name,ret,args in [
            ('create',P,[I,I]),('destroy',None,[P]),('add',I,[P,S]),('remove',I,[P,S]),
            ('video',I,[P,S,P,N]),('audio',I,[P,S,P,N]),('preview',I,[P,S]),
            ('cut',I,[P]),('clear_preview',I,[P]),('mix',I,[P,S,C.c_float,I]),('live',I,[P,S]),
            ('sources',N,[P,P,N]),('tick',I,[P]),('read_video',I,[P,S,P,N]),('read_audio',I,[P,S,P,N])]:
            f=getattr(self.lib,'jbs_'+name);f.restype=ret;f.argtypes=args
        self.handle=self.lib.jbs_create(width,height)
        if not self.handle: raise ValueError('Invalid native engine format')
        self.receiver=None;self.plugin=None;self.host=None
    def call(self,name,*args):
        args=[a.encode() if isinstance(a,str) else a for a in args]
        return getattr(self.lib,'jbs_'+name)(self.handle,*args)
    def require(self,name,*args):
        r=self.call(name,*args)
        if r: raise ValueError(f'Native engine rejected {name}: {r}')
    def sources(self):
        for _ in range(4):
            n=self.call('sources',None,0);b=C.create_string_buffer(n)
            if self.call('sources',b,n)<=n:return b.value.decode().splitlines()
        return []
    def frame(self,selector):
        b=C.create_string_buffer(self.w*self.h*3); self.call('read_video',selector,b,len(b)); return b.raw
    def audio(self,selector):
        b=C.create_string_buffer(6400);self.call('read_audio',selector,b,1600);return b.raw
    def start_receiver(self,plugin,config):
        self.plugin=C.CDLL(str(Path(plugin).resolve()))
        self.host=ReceiverHost(1,self.handle,self.w,self.h,ADD(('jbs_add',self.lib)),ADD(('jbs_remove',self.lib)),VIDEO(('jbs_video',self.lib)),AUDIO(('jbs_audio',self.lib)))
        start=self.plugin.jbs_receiver_start_v1;start.argtypes=[C.POINTER(ReceiverHost),S];start.restype=P
        self.plugin.jbs_receiver_stop_v1.argtypes=[P];self.plugin.jbs_receiver_stop_v1.restype=None
        self.receiver=start(C.byref(self.host),json.dumps(config).encode())
        if not self.receiver: raise RuntimeError('Native Jitsi receiver plugin refused connection')
    def close(self):
        if self.receiver:self.plugin.jbs_receiver_stop_v1(self.receiver);self.receiver=None
        if self.handle:self.lib.jbs_destroy(self.handle);self.handle=None
