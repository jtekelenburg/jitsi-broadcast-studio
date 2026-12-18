"""Integration tests using two WebSocket clients, browser REST and native engine."""
import asyncio
import ctypes as C
import sys
from aiohttp import ClientSession, WSServerHandshakeError
from aiohttp.test_utils import TestServer
from mobile_gateway import create_app
from server import Engine

async def run(library):
    engine=Engine(library,2)
    token="x"*43
    headers={"Authorization":"Bearer "+token}
    async def message(ws,kind):
        packet=await asyncio.wait_for(ws.receive_json(),3)
        assert packet["type"]==kind,packet
        return packet
    try:
        async with TestServer(create_app(engine,token)) as server, ClientSession() as session:
            url=server.make_url("/remote")
            try:
                await session.ws_connect(url)
                raise AssertionError("Unauthenticated socket accepted")
            except WSServerHandshakeError as ex:
                assert ex.status==401
            async with session.ws_connect(url,headers=headers) as a, session.ws_connect(url,headers=headers) as b:
                s=await message(a,"state"); await message(b,"state")
                assert s["state"]["revision"]==0
                assert s["state"]["capabilities"]["mediaControl"] is False
                assert s["state"]["capabilities"]["productionRouting"] is True
                assert s["state"]["capabilities"]["programPreview"] is False
                async def cmd(ws,id,revision,command,args):
                    await ws.send_json(dict(type="command",id=id,revision=revision,command=command,args=args))
                await cmd(a,"invite",0,"guest.invite",{"name":"Mobile guest"})
                s=await message(a,"state"); t=await message(b,"state")
                ack=await message(a,"ack")
                assert ack["ok"] and t==s and s["state"]["revision"]==1
                gid=ack["result"]["id"]; invite=ack["result"]["join_path"].split("#")[1]
                assert invite not in str(s) and s["state"]["invites"][0]["id"]==gid
                async with session.post(server.make_url("/api/invitations/redeem"),json={"token":invite}) as resp:
                    assert resp.status==200
                s=await message(a,"state"); assert await message(b,"state")==s
                assert s["state"]["guests"][0]["status"]=="waiting"
                async with session.post(server.make_url("/api/invitations/redeem"),json={"token":invite}) as resp:
                    assert resp.status==404
                await cmd(a,"stale",1,"guest.admit",{"id":gid})
                assert (await message(a,"state"))["state"]["revision"]==2
                assert not (await message(a,"ack"))["ok"]
                await cmd(a,"admit",2,"guest.admit",{"id":gid})
                s=await message(a,"state"); assert await message(b,"state")==s
                assert (await message(a,"ack"))["ok"] and s["state"]["guests"][0]["status"]=="ready"
                await cmd(b,"source",3,"guest.source",{"id":gid,"source":"2"})
                s=await message(b,"state"); assert await message(a,"state")==s
                assert (await message(b,"ack"))["ok"] and s["state"]["guests"][0]["source"]=="2"
                await cmd(b,"source",4,"guest.source",{"id":gid,"source":"1"})
                assert not (await message(b,"ack"))["ok"]
                await cmd(a,"preview",4,"preview.select",{"id":gid})
                s=await message(a,"state"); assert await message(b,"state")==s
                assert (await message(a,"ack"))["ok"]
                assert s["state"]["preview"] is None
                assert s["state"]["production_routing"]["preview_id"]==gid
                assert not s["state"]["production_routing"]["preview_has_frame"]
                await cmd(a,"cut-no-frame",5,"production.cut",{})
                assert not (await message(a,"ack"))["ok"]
                await cmd(a,"unsupported",5,"guest.mute",{"id":gid,"muted":True})
                assert not (await message(a,"ack"))["ok"]
                async with session.get(server.make_url("/api/production"),headers=headers) as response:
                    assert (await response.json())["production_routing"]["preview_id"]==gid
                async with session.post(server.make_url("/api/production/preview-clear"),headers=headers,json={"revision":4}) as response:
                    assert response.status==409
                async with session.post(server.make_url("/api/production/preview-clear"),headers=headers,json={"revision":5}) as response:
                    assert response.status==200
                s=await message(a,"state"); assert await message(b,"state")==s
                assert s["state"]["production_routing"]["preview_id"] is None
                await cmd(a,"preview-again",6,"preview.select",{"id":gid})
                s=await message(a,"state"); assert await message(b,"state")==s
                assert (await message(a,"ack"))["ok"]
                # Trusted in-process test fixture, never a network frame injection API.
                class Frame(C.Structure):
                    _fields_=[("width",C.c_uint32),("height",C.c_uint32),("stride",C.c_uint32)]
                submit=engine.lib.jbs_production_submit_rgba
                submit.argtypes=[C.c_void_p,C.c_uint64,C.POINTER(Frame),C.POINTER(C.c_uint8),C.c_uint32]
                submit.restype=C.c_int
                pixel=(C.c_uint8*4)(255,0,0,255)
                assert submit(engine.engine,int(gid),C.byref(Frame(1,1,4)),pixel,4)==0
                await cmd(a,"take",7,"production.cut",{})
                s=await message(a,"state"); assert await message(b,"state")==s
                assert (await message(a,"ack"))["ok"] and s["state"]["production_routing"]["program_id"]==gid
                assert s["state"]["program"] is None  # no real physical output
                await cmd(a,"cannot-remove",8,"guest.remove",{"id":gid})
                assert not (await message(a,"ack"))["ok"]
                await cmd(a,"clear",8,"production.clear",{})
                s=await message(a,"state"); assert await message(b,"state")==s
                assert (await message(a,"ack"))["ok"] and s["state"]["production_routing"]["program_id"] is None
                async with session.get(server.make_url("/api/guests"),headers=headers) as response:
                    roster=await response.json()
                    assert roster["guests"][0]["channel"]==2
                async with session.post(server.make_url("/api/guests/"+gid+"/green-room"),headers=headers,json={}) as response:
                    assert response.status==200
                s=await message(a,"state"); assert await message(b,"state")==s
                assert s["state"]["revision"]==10 and s["state"]["guests"][0]["source"]=="0"
                await cmd(b,"remove",10,"guest.remove",{"id":gid})
                s=await message(b,"state"); assert await message(a,"state")==s
                assert (await message(b,"ack"))["ok"] and not s["state"]["guests"]
                async with session.get(server.make_url("/api/guests"),headers=headers) as response:
                    assert (await response.json())["guests"]==[]
                async with session.get(server.make_url("/guest")) as response:
                    assert response.status==200 and "Guest check-in" in await response.text()
        print("mobile WebSocket and shared REST integration passed")
    finally: engine.close()

if __name__=="__main__": asyncio.run(run(sys.argv[1]))
