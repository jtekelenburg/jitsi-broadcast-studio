"""Shared HTTPS/WebSocket gateway for the JBS Remote Flutter v0.1 client.

Use this *instead of* server.py, not alongside it. One native engine owns
the roster. Media commands are explicitly rejected until real adapters exist.
"""
import argparse
import contextlib
import asyncio
from collections import deque
import hmac
import json
import os
import ssl
import time
from aiohttp import web, WSMsgType
from server import Engine, NativeError, OPERATIONS, WEB, integer

NATIVE_ERRORS = {1:400, 2:409, 3:500, 4:404, 5:409, 6:409}
HEADERS = {
    "Cache-Control":"no-store", "Referrer-Policy":"no-referrer",
    "X-Content-Type-Options":"nosniff",
    "Content-Security-Policy":"default-src 'self'; script-src 'self'; style-src 'self'; media-src 'self' blob:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'",
}
CAPABILITIES = {"guestManagement":True, "invitations":True, "txAssignment":True,
                "permissions":True, "mediaControl":False, "ifbRouting":False,
                "programPreview":False, "productionRouting":True, "audioRouting":True}
STATIC = {"/":("controller.html","text/html"), "/guest":("guest.html","text/html"),
          "/controller.js":("controller.js","text/javascript"),
          "/guest.js":("guest.js","text/javascript"), "/style.css":("style.css","text/css")}

def identifier(value):
    if not isinstance(value,str) or not value.isascii() or not value.isdigit() or len(value)>20:
        raise ValueError("Invalid guest ID")
    return integer(int(value),1,2**64-1)

def name_value(value):
    if not isinstance(value,str) or not value.strip() or "\0" in value or len(value.strip().encode("utf-8"))>95:
        raise ValueError("Invalid guest name")
    return value.strip()

def reply(status,data):
    return web.json_response(data,status=status,headers=HEADERS)

def create_app(engine, operator_token):
    if not operator_token or not operator_token.isascii():
        raise ValueError("Operator token required")
    auth = b"Bearer "+operator_token.encode("ascii")
    lock=asyncio.Lock()
    clients=set()
    redeemed_attempts=deque()
    revision=0

    def authorized(request):
        return hmac.compare_digest(request.headers.get("Authorization","").encode("utf-8"),auth)

    def snapshot():
        rows=engine.list()
        # v0.1 accepts waiting/ready only. Retain the exact lifecycle in extra
        # fields and expose invited records separately. No fabricated media.
        guests=[dict(id=g["id"],name=g["name"],
                     status="ready" if g["state"]=="admitted" else "waiting",
                     source=str(g["channel"]),muted=True,gain=0.0,ifb=False,
                     lifecycle=g["state"],permissions=g["permissions"])
                for g in rows if g["state"] in ("green-room","admitted")]
        invites=[dict(id=g["id"],name=g["name"],status=g["state"])
                 for g in rows if g["state"] in ("invited","disconnected","rejected")]
        return {"type":"state","state":dict(revision=revision,program=None,preview=None,
            recording=False,streaming=False,guests=guests,invites=invites,
            capabilities=CAPABILITIES,media_status="unavailable",production_routing=engine.production(),audio_routing=engine.audio(rows))}

    async def send(ws,msg):
        await asyncio.wait_for(ws.send_json(msg),3)

    async def broadcast():
        nonlocal revision
        revision+=1
        state=snapshot()
        sockets=tuple(clients)
        results=await asyncio.gather(*(send(ws,state) for ws in sockets),return_exceptions=True)
        for ws,result in zip(sockets,results):
            if isinstance(result,BaseException):
                clients.discard(ws)
                with contextlib.suppress(Exception):
                    await asyncio.wait_for(ws.close(),1)

    def modify(guest_id,action,args):
        if action in OPERATIONS: engine.call("guest_transition",guest_id,OPERATIONS[action])
        elif action=="channel": engine.call("guest_assign_channel",guest_id,integer(args.get("channel"),0,512))
        elif action=="permissions": engine.call("guest_set_permissions",guest_id,integer(args.get("permissions"),0,63))
        elif action=="remove": engine.call("guest_remove",guest_id)
        elif action=="invite": return engine.issue(guest_id,integer(args.get("ttl",3600),1,86400))
        elif action=="revoke": engine.call("invitation_revoke",guest_id)
        else: raise ValueError("Unsupported guest action")
        return {"ok":True}

    def mobile_command(command,args):
        if command=="guest.invite":
            ttl=integer(args.get("ttl",3600),1,86400)
            result=engine.create(name_value(args.get("name")))
            gid=identifier(result["id"])
            try:
                invite=engine.issue(gid,ttl)
            except Exception:
                engine.call("guest_remove",gid)
                raise
            # Only the initiating operator receives the token. v0.1 ignores
            # ack.result; a future app revision can display/share this path.
            return {"id":result["id"],"join_path":"/guest#"+invite["token"],
                    "expires_in":invite["expires_in"]}
        actions={"guest.admit":"admit","guest.greenroom":"green-room",
                 "guest.remove":"remove","guest.disconnect":"disconnect",
                 "guest.reject":"reject","guest.permissions":"permissions",
                 "guest.revoke":"revoke","guest.invite.reissue":"invite"}
        if command=="guest.source":
            source=args.get("source")
            if not isinstance(source,str) or not source.isascii() or not source.isdigit() or len(source)>3:
                raise ValueError("Use a numeric TX channel (0 unassigns)")
            return modify(identifier(args.get("id")),"channel",{"channel":int(source)})
        if command in actions:
            result=modify(identifier(args.get("id")),actions[command],args)
            if command=="guest.invite.reissue":
                return {"join_path":"/guest#"+result["token"],"expires_in":result["expires_in"]}
            return result
        if command in ("preview.select","preview.clear","production.cut","production.clear"):
            return production_command(command,args)
        if command=="audio.configure":
            return audio_command(args)
        if command in ("guest.mute","guest.gain","guest.ifb","streaming.set","recording.set"):
            raise ValueError("Media engine not connected; command unavailable")
        raise ValueError("Unsupported command")

    def audio_command(args):
        gid=identifier(args.get("id"))
        config=args.get("config")
        if not isinstance(config,dict): raise ValueError("Audio configuration required")
        values={}
        for key in ("program_enabled","muted","ifb_enabled"):
            value=config.get(key)
            if type(value) is not bool: raise ValueError("Boolean required")
            values[key]=int(value)
        for key in ("gain","ifb_gain","duck_gain"):
            value=config.get(key)
            if type(value) not in (int,float) or not 0<=value<=1: raise ValueError("Linear gain out of range")
            values[key]=float(value)
        return engine.audio_configure(gid,values)

    def production_command(command,args):
        if command=="preview.select": engine.call("production_select_preview",identifier(args.get("id")))
        elif command=="preview.clear": engine.call("production_select_preview",0)
        elif command=="production.cut": engine.call("production_cut")
        elif command=="production.clear": engine.call("production_clear_program")
        else: raise ValueError("Unsupported production action")
        return engine.production()

    async def remote(request):
        if not authorized(request): return reply(401,{"error":"unauthorized"})
        # Browser cross-origin upgrades are not needed for the native app.
        if request.headers.get("Origin"): return reply(403,{"error":"browser websocket origin not supported"})
        ws=web.WebSocketResponse(heartbeat=20,max_msg_size=16384)
        seen=set()
        try:
            async with lock:
                if len(clients)>=32: return reply(503,{"error":"controller capacity reached"})
                await ws.prepare(request)
                clients.add(ws)
                await send(ws,snapshot())
            async for msg in ws:
                if msg.type!=WSMsgType.TEXT: continue
                cid=None
                try:
                    m=json.loads(msg.data)
                    if not isinstance(m,dict): raise ValueError("Invalid message")
                    cid=m.get("id")
                    if not isinstance(cid,str) or not 1<=len(cid)<=100:
                        cid=None
                        raise ValueError("Invalid command ID")
                    if m.get("type")!="command" or not isinstance(m.get("command"),str):
                        raise ValueError("Invalid command envelope")
                    async with lock:
                        if cid in seen: raise ValueError("Duplicate command")
                        if len(seen)>=10000: raise ValueError("Reconnect session")
                        seen.add(cid)
                        if type(m.get("revision")) is not int or m["revision"]!=revision:
                            await send(ws,snapshot())
                            raise ValueError("State changed; review and retry")
                        args=m.get("args",{})
                        if not isinstance(args,dict): raise ValueError("Invalid arguments")
                        result=mobile_command(m["command"],args)
                        await broadcast()
                        await send(ws,{"type":"ack","id":cid,"ok":True,"result":result})
                except (ValueError,TypeError,KeyError,NativeError) as exc:
                    message="Operation rejected (native code %s)"%exc.code if isinstance(exc,NativeError) else str(exc)
                    await send(ws,{"type":"ack","id":cid,"ok":False,"error":message})
        finally:
            clients.discard(ws)
        return ws

    async def json_body(request):
        if request.content_type!="application/json": raise ValueError("JSON required")
        body=await request.json()
        if not isinstance(body,dict): raise ValueError("Object required")
        return body

    async def roster(request):
        if not authorized(request): return reply(401,{"error":"unauthorized"})
        async with lock: return reply(200,{"guests":engine.list()})

    async def rest(request):
        public=request.path=="/api/invitations/redeem"
        if not public and not authorized(request): return reply(401,{"error":"unauthorized"})
        try:
            args=await json_body(request)
            async with lock:
                if public:
                    now=time.monotonic()
                    while redeemed_attempts and redeemed_attempts[0]<=now-60: redeemed_attempts.popleft()
                    if len(redeemed_attempts)>=120: return reply(429,{"error":"try again later"})
                    redeemed_attempts.append(now)
                    token=args.get("token")
                    if not isinstance(token,str) or len(token)!=64 or any(c not in "0123456789abcdef" for c in token):
                        return reply(404,{"error":"invalid or expired invitation"})
                    result=engine.redeem(token)
                    status=200
                elif request.path=="/api/guests":
                    result=engine.create(name_value(args.get("name")))
                    status=201
                else:
                    action=request.match_info["action"]
                    result=modify(identifier(request.match_info["id"]),action,args)
                    status=201 if action=="invite" else 200
                await broadcast()
                return reply(status,result)
        except (ValueError,TypeError,UnicodeError,OverflowError):
            return reply(400,{"error":"invalid request"})
        except NativeError as exc:
            return reply(NATIVE_ERRORS.get(exc.code,500),{"error":"invalid or expired invitation" if public else "operation rejected","code":exc.code})

    async def production_rest(request):
        if not authorized(request): return reply(401,{"error":"unauthorized"})
        try:
            if request.method=="GET":
                async with lock: return reply(200,{"revision":revision,"production_routing":engine.production()})
            args=await json_body(request)
            async with lock:
                if type(args.get("revision")) is not int or args["revision"]!=revision:
                    return reply(409,{"error":"state changed","revision":revision,"production_routing":engine.production()})
                command={"preview":"preview.select","preview-clear":"preview.clear","cut":"production.cut","clear":"production.clear"}.get(request.match_info["action"])
                result=production_command(command,args)
                await broadcast()
                return reply(200,{"revision":revision,"production_routing":result})
        except (ValueError,TypeError,UnicodeError,OverflowError):
            return reply(400,{"error":"invalid request"})
        except NativeError as exc:
            return reply(NATIVE_ERRORS.get(exc.code,500),{"error":"operation rejected","code":exc.code})

    async def audio_rest(request):
        if not authorized(request): return reply(401,{"error":"unauthorized"})
        try:
            if request.method=="GET":
                async with lock: return reply(200,{"revision":revision,"audio_routing":engine.audio()})
            args=await json_body(request)
            async with lock:
                if type(args.get("revision")) is not int or args["revision"]!=revision:
                    return reply(409,{"error":"state changed","revision":revision,"audio_routing":engine.audio()})
                args["id"]=request.match_info["id"]
                result=audio_command(args)
                await broadcast()
                return reply(200,{"revision":revision,"audio_channel":result})
        except (ValueError,TypeError,UnicodeError,OverflowError):
            return reply(400,{"error":"invalid request"})
        except NativeError as exc:
            return reply(NATIVE_ERRORS.get(exc.code,500),{"error":"operation rejected","code":exc.code})

    async def static(request):
        filename,mime=STATIC[request.path]
        return web.Response(body=(WEB/filename).read_bytes(),content_type=mime,headers=HEADERS)

    async def shutdown(app):
        await asyncio.gather(*(ws.close(code=1001,message=b"Server shutting down") for ws in tuple(clients)),return_exceptions=True)

    app=web.Application(client_max_size=4096)
    app.on_shutdown.append(shutdown)
    app.router.add_get("/remote",remote)
    app.router.add_get("/api/guests",roster)
    app.router.add_get("/api/audio",audio_rest)
    app.router.add_post("/api/audio/{id}",audio_rest)
    app.router.add_get("/api/production",production_rest)
    app.router.add_post("/api/production/{action}",production_rest)
    app.router.add_post("/api/guests",rest)
    app.router.add_post("/api/guests/{id}/{action}",rest)
    app.router.add_post("/api/invitations/redeem",rest)
    for path in STATIC: app.router.add_get(path,static)
    return app

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--library",required=True)
    p.add_argument("--cert",required=True)
    p.add_argument("--key",required=True)
    p.add_argument("--bind",default="127.0.0.1")
    p.add_argument("--port",type=int,default=8443)
    p.add_argument("--channels",type=int,default=32)
    a=p.parse_args()
    token=os.environ.get("JBS_OPERATOR_TOKEN","")
    if len(token)<43 or not token.isascii() or any(c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_" for c in token):
        p.error("Set JBS_OPERATOR_TOKEN to a random URL-safe token of at least 43 characters")
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version=ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(a.cert,a.key)
    engine=Engine(a.library,a.channels)
    try: web.run_app(create_app(engine,token),host=a.bind,port=a.port,ssl_context=ctx,access_log=None)
    finally: engine.close()

if __name__=="__main__": main()
