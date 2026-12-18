"""Headless native media engine with authenticated mobile remote control.
A real native Jitsi receiver plugin implementing include/jbs_native.h is required.
No browser or simulated participant media is used by this server.
"""
import argparse, asyncio, os, ssl, time, json, uuid, struct
from pathlib import Path
from aiohttp import web
from control import create_app
from native import Engine
from ffmpeg_sink import Sink

class Gateway:
    browser_publish=False
    def __init__(self,engine,token,origin):
        self.engine=engine;self.token=token;self.origin=origin.rstrip('/');self.outputs={};self.worker=None
    def origin_ok(self,r):return r.headers.get('Origin')==self.origin
    def install(self,app,state,invites,update):
        self.state=state;self.update=update
        app.on_startup.append(self.start);app.on_cleanup.append(self.stop)
        app.router.add_get('/native/frame/{source}',self.frame)
    async def start(self,app):
        await self.update(lambda s:s.update(engine_online=True) or True)
        self.worker=asyncio.create_task(self.clock())
    async def stop(self,app):
        if self.worker:
            self.worker.cancel()
            try:await self.worker
            except asyncio.CancelledError:pass
        for sink in self.outputs.values():await asyncio.to_thread(sink.close)
        self.engine.close()
    async def state_changed(self,state): pass
    async def clock(self):
        t=time.monotonic();poll=0
        while True:
            t+=1/30; self.engine.call('tick')
            if self.outputs:
                video=self.engine.frame('program');audio=self.engine.audio('program')
                for k,sink in tuple(self.outputs.items()):
                    try:sink.push(video,audio)
                    except ValueError:
                        self.outputs.pop(k,None);await asyncio.to_thread(sink.close)
                        await self.update(lambda s,k=k:s.update({k:False,'output_error':k+' stopped'}) or True)
            poll+=1
            if poll%8==0:
                ids=set(self.engine.sources())
                def sync(s):
                    changed=False
                    bysource={g['source']:g for g in s['guests']}
                    for id in sorted(ids):
                        if id not in bysource:
                            s['guests'].append(dict(id=id,name=id,status='waiting',source=id,muted=True,gain=.5,ifb=False,live=False,native=True));changed=True
                    for g in s['guests']:
                        live=g['source'] in ids and bool(self.engine.call('live',g['source']))
                        if g.get('live')!=live:g['live']=live;changed=True
                    for bus in ('program','preview'):
                        g=next((g for g in s['guests'] if g['id']==s[bus]),None)
                        if g and g['source'] not in ids:s[bus]=None;changed=True
                    return changed
                await self.update(sync)
            now=time.monotonic()
            if t<now-.15:t=now
            await asyncio.sleep(max(0,t-now))
    def source(self,s,id):
        return next((g['source'] for g in s['guests'] if g['id']==id),None)
    async def apply_command(self,old,new,c,args):
        e=self.engine;id=args.get('id');source=self.source(old,id)
        if c=='preview.select':
            e.require('preview',source)
        elif c=='production.cut':e.require('cut')
        elif c in ('guest.mute','guest.gain'):
            g=next(g for g in new['guests'] if g['id']==id)
            e.require('mix',source,g['gain'],int(g['muted']))
        elif c in ('guest.greenroom','guest.remove'):
            if c=='guest.remove':
                # Receiver owns the Jitsi endpoint; do not silently claim it was disconnected.
                if source in e.sources():raise ValueError('Disconnect the participant in the native Jitsi client first')
            elif source in e.sources():
                e.require('mix',source,0.0,1)
                next(g for g in new['guests'] if g['id']==id)['muted']=True
            if old['preview']==id:e.require('clear_preview')
        elif c=='guest.source':
            if args['source'] not in e.sources():raise ValueError('Native participant source not found')
            if id in (old['program'],old['preview']):raise ValueError('Take source off both buses first')
            # IDs are owned by the native Jitsi receiver; avoid remapping an active endpoint.
            if source in e.sources():raise ValueError('Native endpoint mapping is immutable while connected')
        elif c=='guest.admit':
            if not source or not e.call('live',source):raise ValueError('Native source is offline')
        elif c=='guest.ifb':raise ValueError('Native IFB mixer not implemented')
        elif c in ('recording.set','streaming.set'):
            k=c.split('.')[0];enabled=args['enabled']
            if enabled==old[k]:return
            if enabled:
                src=self.source(old,old['program'])
                if not src or not e.call('live',src):raise ValueError('Select a live program first')
                if k=='recording':
                    root=Path(os.environ.get('STUDIO_RECORDINGS','recordings'));root.mkdir(parents=True,exist_ok=True)
                    dest=str(root/('program-'+uuid.uuid4().hex+'.mkv'));kind='record'
                else:kind=os.environ.get('STUDIO_OUTPUT_KIND','rtmp');dest=os.environ.get('STUDIO_OUTPUT_DESTINATION','')
                if not dest:raise ValueError('Configure output destination on server')
                sink=Sink(e.w,e.h,dest,kind,os.environ.get('STUDIO_ENCODER','libx264'))
                self.outputs[k]=sink
            else:
                sink=self.outputs.pop(k,None)
                if sink:await asyncio.to_thread(sink.close)
    async def frame(self,r):
        import hmac
        if not hmac.compare_digest(r.headers.get('Authorization',''),'Bearer '+self.token):raise web.HTTPUnauthorized()
        id=r.match_info['source']
        if id not in ('program','preview') and id not in self.engine.sources():raise web.HTTPNotFound()
        # Diagnostic still output: BMP, top-down RGB->BGR. Not a WebRTC monitor.
        rgb=self.engine.frame(id);w,h=self.engine.w,self.engine.h;stride=(w*3+3)&~3
        pixels=bytearray(stride*h)
        for y in range(h):
            row=rgb[y*w*3:(y+1)*w*3];offset=y*stride
            pixels[offset:offset+w*3:3]=row[2::3];pixels[offset+1:offset+w*3:3]=row[1::3];pixels[offset+2:offset+w*3:3]=row[0::3]
        head=struct.pack('<2sIHHI',b'BM',54+len(pixels),0,0,54)+struct.pack('<IiiHHIIiiII',40,w,-h,1,24,0,len(pixels),0,0,0,0)
        return web.Response(body=head+pixels,content_type='image/bmp',headers={'Cache-Control':'no-store'})

def build(engine,token,origin,coordinator=None):
    gateway=Gateway(engine,token,origin);return create_app(token,coordinator,origin,live=gateway)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--library',required=True);p.add_argument('--receiver',required=True);p.add_argument('--receiver-config',required=True);p.add_argument('--host',default='127.0.0.1');p.add_argument('--port',type=int,default=8765);p.add_argument('--cert');p.add_argument('--key');a=p.parse_args()
    token=os.environ.get('STUDIO_TOKEN','');origin=os.environ.get('PUBLIC_GUEST_URL',f'http://localhost:{a.port}')
    if len(token)<24:p.error('Set strong STUDIO_TOKEN')
    context=None
    if a.cert and a.key:
        context=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);context.load_cert_chain(a.cert,a.key)
    elif a.host not in ('127.0.0.1','localhost','::1') or a.cert or a.key:p.error('TLS required outside loopback')
    engine=Engine(a.library)
    try:
        engine.start_receiver(a.receiver,json.loads(Path(a.receiver_config).read_text()))
        web.run_app(build(engine,token,origin,os.environ.get('COORDINATOR_TOKEN')),host=a.host,port=a.port,ssl_context=context,access_log=None)
    finally:engine.close()
