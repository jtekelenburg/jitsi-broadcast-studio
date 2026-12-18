"""Reference simulator only: no Jitsi or production media integration."""
import argparse
import asyncio
import copy
import hmac
import json
import os
import ssl
import uuid
import secrets
import time
import html
from datetime import datetime, timezone
from urllib.parse import urlsplit
from aiohttp import web

def initial():
    return dict(revision=0, program='host',preview='g1',recording=False,streaming=False,
                guests=[dict(id=i,name=n,status=s,muted=m,gain=g,source=x,ifb=False)
                        for i,n,s,m,g,x in [('host','Host','ready',False,.8,'1'),
                        ('g1','Guest 01','ready',False,.7,'2'),
                        ('g2','Guest 02','waiting',True,.5,'3')]], invites=[])

def apply(current, command, args):
    s=copy.deepcopy(current)
    def target():
        for g in s['guests']:
            if g['id']==args.get('id'): return g
        raise ValueError('Unknown guest')
    def boolean(key):
        v=args.get(key)
        if not isinstance(v,bool): raise ValueError('Expected boolean')
        return v
    if command=='preview.select':
        if target()['status']!='ready': raise ValueError('Admit the guest first')
        s['preview']=target()['id']
    elif command=='production.cut':
        if s['preview'] is None: raise ValueError('Select a preview source')
        s['program'],s['preview']=s['preview'],s['program']
    elif command=='guest.invite':
        name=args.get('name','')
        if not isinstance(name,str) or not 1<=len(name.strip())<=80: raise ValueError('Invalid guest name')
        scheduled=args.get('scheduled','')
        if scheduled:
            if not isinstance(scheduled,str): raise ValueError('Invalid schedule')
            try:
                dt=datetime.fromisoformat(scheduled.replace('Z','+00:00'))
                if dt.tzinfo is None: raise ValueError()
                scheduled=dt.astimezone(timezone.utc).isoformat()
            except ValueError: raise ValueError('Use an ISO 8601 timestamp with timezone')
        s['invites'].append(dict(id='invite-'+uuid.uuid4().hex,name=name.strip(),status='pending',
                                 scheduled=scheduled, expires=int(time.time())+86400))
    elif command=='invite.revoke':
        inv=next((i for i in s['invites'] if i['id']==args.get('id')),None)
        if inv is None: raise ValueError('Unknown invitation')
        inv['status']='revoked'
    elif command=='guest.message':
        text=args.get('text','')
        if not isinstance(text,str) or not 1<=len(text.strip())<=500: raise ValueError('Invalid message')
        target().setdefault('messages',[]).append(dict(sender='producer',text=text.strip()))
    elif command=='guest.check':
        check=args.get('check')
        if check not in ('pending','passed','failed'): raise ValueError('Invalid check status')
        target()['technical_check']=check
    elif command=='guest.admit':
        if target()['status']!='waiting': raise ValueError('Guest is not waiting')
        target()['status']='ready'
    elif command in ('guest.greenroom','guest.remove'):
        g=target()
        if g['id']==s['program']: raise ValueError('Take guest off air first')
        if command=='guest.remove': s['guests'].remove(g)
        else: g.update(status='waiting',ifb=False)
        if g['id']==s['preview']: s['preview']=None
    elif command=='guest.mute': target()['muted']=boolean('muted')
    elif command=='guest.ifb': target()['ifb']=boolean('enabled')
    elif command=='guest.gain':
        value=args.get('gain')
        if type(value) not in (int,float) or not 0<=value<=1: raise ValueError('Gain must be between 0 and 1')
        target()['gain']=value
    elif command=='guest.source':
        value=args.get('source','')
        if not isinstance(value,str) or not 1<=len(value.strip())<=20: raise ValueError('Invalid source')
        value=value.strip()
        if any(g['source']==value and g['id']!=target()['id'] for g in s['guests']): raise ValueError('Source already assigned')
        target()['source']=value
    elif command in ('streaming.set','recording.set'): s[command.split('.')[0]]=boolean('enabled')
    else: raise ValueError('Unsupported command')
    s['revision']+=1
    return s

def create_app(token, coordinator_token=None, public_url=None, *, live=None):
    if not token: raise ValueError('A simulator access token is required')
    if coordinator_token and hmac.compare_digest(token,coordinator_token):
        raise ValueError('Tokens must differ')
    if public_url:
        u=urlsplit(public_url)
        if u.scheme not in ('http','https') or not u.netloc or u.username or u.password or u.path not in ('','/') or u.query or u.fragment:
            raise ValueError('Use an absolute public origin')
        public_url=public_url.rstrip('/')
    state=initial() if live is None else dict(revision=0,program=None,preview=None,recording=False,streaming=False,guests=[],invites=[],engine_online=False,live_mode=True)
    invite_tokens={}
    coordinator_commands={'guest.invite','invite.revoke','guest.admit','guest.greenroom','guest.remove','guest.source','guest.mute','guest.ifb','guest.message','guest.check'}
    clients=set()
    lock=asyncio.Lock()
    async def send(ws,msg):
        await asyncio.wait_for(ws.send_json(msg), timeout=3)
    async def snapshot(ws):
        await send(ws,dict(type='state',state=state))
    async def broadcast():
        results=await asyncio.gather(*(snapshot(ws) for ws in tuple(clients)),return_exceptions=True)
        # Closed sockets are removed by handlers.
        return results
    async def remote(request):
        nonlocal state
        given=request.headers.get('Authorization','')
        ws=web.WebSocketResponse(heartbeat=20,max_msg_size=16384)
        if request.path == '/remote/browser':
            if not live or not live.origin_ok(request): raise web.HTTPForbidden()
            await ws.prepare(request)
            try:
                auth=await asyncio.wait_for(ws.receive_json(),5)
                given='Bearer '+auth.get('token','')
            except Exception:
                await ws.close(code=1008); return ws
        if hmac.compare_digest(given,'Bearer '+token): role='director'
        elif coordinator_token and hmac.compare_digest(given,'Bearer '+coordinator_token): role='coordinator'
        else:
            if ws.prepared: await ws.close(code=1008); return ws
            raise web.HTTPUnauthorized()
        if not ws.prepared: await ws.prepare(request)
        async with lock:
            clients.add(ws)
            await send(ws,dict(type='session',role=role))
            await snapshot(ws)
        seen=set()
        try:
            async for msg in ws:
                if msg.type!=web.WSMsgType.TEXT: continue
                cid=None
                try:
                    m=json.loads(msg.data)
                    if not isinstance(m,dict): raise ValueError('Invalid message')
                    cid=m.get('id')
                    if m.get('type')!='command' or not isinstance(cid,str) or len(cid)>100: raise ValueError('Invalid command envelope')
                    async with lock:
                        if cid in seen: raise ValueError('Duplicate command')
                        if len(seen)>=10000: raise ValueError('Reconnect session')
                        seen.add(cid)
                        if m.get('revision')!=state['revision']:
                            await snapshot(ws)
                            raise ValueError('State changed; review and retry')
                        args=m.get('args',{})
                        if not isinstance(args,dict): raise ValueError('Invalid arguments')
                        command=m.get('command')
                        if role=='coordinator' and command not in coordinator_commands:
                            raise ValueError('Permission denied')
                        candidate=apply(state,command,args)
                        if live: await live.apply_command(state,candidate,command,args)
                        state=candidate
                        if command=='guest.invite' and public_url:
                            inv=state['invites'][-1]
                            secret=secrets.token_urlsafe(32)
                            invite_tokens[secret]=inv['id']
                            inv['url']=public_url+'/guest/'+secret
                        await broadcast()
                        if live: await live.state_changed(state)
                        await send(ws,dict(type='ack',id=cid,ok=True))
                except (ValueError,TypeError,KeyError) as e:
                    await send(ws,dict(type='ack',id=cid,ok=False,error=str(e)))
        finally: clients.discard(ws)
        return ws
    async def guest_page(request):
        nonlocal state
        secret=request.match_info['secret']
        async with lock:
            iid=invite_tokens.get(secret)
            inv=next((i for i in state['invites'] if i['id']==iid),None)
            if not inv or inv['status']=='revoked' or inv['expires']<=time.time():
                raise web.HTTPNotFound()
            g=next((g for g in state['guests'] if g.get('invite_id')==iid),None)
            if inv['status']=='checked-in' and not g: raise web.HTTPGone()
            if request.method=='POST':
                # The unguessable URL is a bearer credential. Never include it in external links.
                origin=request.headers.get('Origin')
                if origin and origin!=public_url: raise web.HTTPForbidden()
                data=await request.post()
                action=data.get('action')
                if action=='checkin' and inv['status']=='pending':
                    source='guest-'+uuid.uuid4().hex[:10]
                    g=dict(id=uuid.uuid4().hex,name=inv['name'],status='waiting',muted=True,gain=.5,source=source,ifb=False,
                          invite_id=iid,technical_check='pending',device_report={'camera':data.get('camera')=='yes','microphone':data.get('microphone')=='yes'},
                          messages=[])
                    state['guests'].append(g)
                    inv['status']='checked-in'
                elif action=='message' and g:
                    message=data.get('message','')
                    if not isinstance(message,str) or not 1<=len(message.strip())<=500: raise web.HTTPBadRequest()
                    g['messages'].append(dict(sender='guest',text=message.strip()))
                else: raise web.HTTPBadRequest()
                state['revision']+=1
                await broadcast()
                if live: await live.state_changed(state)
                raise web.HTTPSeeOther(location=request.path,headers={'Cache-Control':'no-store','Referrer-Policy':'no-referrer'})
            name=html.escape(inv['name'])
            content='<h1>Welcome, '+name+'</h1><p>'+('Jitsi Broadcast Studio guest coordination. Join the separate Jitsi meeting supplied by your producer.' if live else 'Jitsi Broadcast Studio guest check-in (control simulator; no media connection).')+'</p>'
            if not g:
                content+='<form method="post"><input type="hidden" name="action" value="checkin"><label><input type="checkbox" name="camera" value="yes"> Camera available (self-report)</label><br><label><input type="checkbox" name="microphone" value="yes"> Microphone available (self-report)</label><br><button>Check in</button></form>'
            else:
                content+='<p>Studio status: '+html.escape(g['status'])+'</p><p>Technical check: '+html.escape(g.get('technical_check','pending'))+'</p>'
                for msg in g.get('messages',[]): content+='<p><b>'+html.escape(msg['sender'])+':</b> '+html.escape(msg['text'])+'</p>'
                content+='<form method="post"><input type="hidden" name="action" value="message"><label>Message to producer<input name="message" maxlength="500" required></label><button>Send</button></form><p>Refresh this page to see new messages.</p>'
            if live and getattr(live,'browser_publish',False) and g: content+='<p><a href="/publish/'+secret+'">Open live camera and microphone</a></p>'
            page='<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Guest check-in</title><style>body{font:17px system-ui;background:#10151e;color:#f0f4ff;max-width:580px;margin:40px auto;padding:20px}input,button{font:inherit;margin:12px 0;padding:8px}button{background:#86bfff;color:#102036;border:0;border-radius:8px}</style>'+content+'</html>'
            return web.Response(text=page,content_type='text/html',headers={'Cache-Control':'no-store','Referrer-Policy':'no-referrer','Content-Security-Policy':"default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'"})
    app=web.Application(client_max_size=16384); app.router.add_get('/remote',remote)
    app.router.add_route('GET','/guest/{secret}',guest_page)
    app.router.add_route('POST','/guest/{secret}',guest_page)
    if live:
        app.router.add_get('/remote/browser',remote)
        async def update(mutator):
            nonlocal state
            async with lock:
                if mutator(state):
                    state['revision']+=1
                    await broadcast()
                    await live.state_changed(state)
        live.install(app, lambda: state, invite_tokens, update)
    return app

