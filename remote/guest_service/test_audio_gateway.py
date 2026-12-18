"""Verify native audio configuration and real PCM meters through shared gateway."""
import asyncio
import ctypes as C
import sys
from aiohttp import ClientSession
from aiohttp.test_utils import TestServer
from mobile_gateway import create_app
from server import Engine

async def run(lib):
    e=Engine(lib,2)
    gid=e.create("Audio guest")["id"]
    for action in (0,1): e.call("guest_transition",int(gid),action)
    e.call("guest_assign_channel",int(gid),1)
    token="x"*43
    headers={"Authorization":"Bearer "+token}
    config=dict(program_enabled=True,muted=False,gain=.5,ifb_enabled=True,ifb_gain=1.,duck_gain=0.)
    async def get(ws,kind):
        msg=await asyncio.wait_for(ws.receive_json(),3)
        assert msg["type"]==kind,msg
        return msg
    try:
        async with TestServer(create_app(e,token)) as server, ClientSession() as session:
            async with session.ws_connect(server.make_url("/remote"),headers=headers) as a, session.ws_connect(server.make_url("/remote"),headers=headers) as b:
                s=await get(a,"state"); await get(b,"state")
                assert s["state"]["capabilities"]["audioRouting"] and not s["state"]["capabilities"]["mediaControl"]
                assert s["state"]["audio_routing"]["channels"][0]["meter"]["fresh"] is False
                async def cmd(id,rev,command,args):
                    await a.send_json(dict(type="command",id=id,revision=rev,command=command,args=args))
                await cmd("deny",0,"audio.configure",dict(id=gid,config=config))
                assert not (await get(a,"ack"))["ok"]
                await cmd("permission",0,"guest.permissions",dict(id=gid,permissions=9))
                s=await get(a,"state"); assert await get(b,"state")==s; assert (await get(a,"ack"))["ok"]
                await cmd("config",1,"audio.configure",dict(id=gid,config=config))
                s=await get(a,"state"); assert await get(b,"state")==s; assert (await get(a,"ack"))["ok"]
                assert s["state"]["audio_routing"]["channels"][0]["config"]["gain"]==.5
                class Input(C.Structure):
                    _fields_=[("id",C.c_uint64),("samples",C.POINTER(C.c_float))]
                process=e.lib.jbs_audio_process
                process.argtypes=[C.c_void_p,C.POINTER(Input),C.c_uint32,C.POINTER(C.c_float),C.POINTER(C.c_float),C.c_void_p,C.c_uint32]
                process.restype=C.c_int
                data=(C.c_float*480)(*([.8]*480)); output=(C.c_float*480)()
                assert process(e.engine,C.byref(Input(int(gid),data)),1,None,output,None,0)==0
                assert abs(output[0]-.4)<.001
                async with session.get(server.make_url("/api/audio"),headers=headers) as response:
                    assert response.status==200
                    audio=(await response.json())["audio_routing"]
                    assert audio["program_meter"]["fresh"] and abs(audio["program_meter"]["rms"]-.4)<.001
                async with session.post(server.make_url("/api/audio/"+gid),headers=headers,json=dict(revision=1,config=config)) as response:
                    assert response.status==409
                config["muted"]=True
                async with session.post(server.make_url("/api/audio/"+gid),headers=headers,json=dict(revision=2,config=config)) as response:
                    assert response.status==200
                s=await get(a,"state"); assert await get(b,"state")==s
                assert s["state"]["audio_routing"]["channels"][0]["config"]["muted"]
                assert process(e.engine,C.byref(Input(int(gid),data)),1,None,output,None,0)==0 and output[0]==0
                async with session.get(server.make_url("/api/audio")) as response: assert response.status==401
        print("audio gateway integration passed")
    finally:e.close()

if __name__=="__main__": asyncio.run(run(sys.argv[1]))
