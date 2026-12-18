import asyncio, ctypes as C, os, subprocess, tempfile, unittest, sys
from pathlib import Path
from aiohttp.test_utils import TestClient, TestServer
ROOT=Path(__file__).resolve().parents[1];sys.path.insert(0,str(ROOT))
from native import Engine
from ffmpeg_sink import Sink
from server import build
LIB=os.environ.get('JBS_NATIVE_LIBRARY',str(ROOT/'build/libjbs_native.so'))
class TestNative(unittest.IsolatedAsyncioTestCase):
    async def test_gateway_live_cut(self):
        e=Engine(LIB,32,32);e.require('add','alice');rgb=C.create_string_buffer(bytes([120])*3072);e.require('video','alice',rgb,3072)
        token='strong-test-token-123456'
        async with TestClient(TestServer(build(e,token,'http://localhost:8765'))) as client:
            async with client.ws_connect('/remote',headers={'Authorization':'Bearer '+token}) as remote:
                await remote.receive_json();s=(await remote.receive_json())['state']
                while not s['guests']:s=(await remote.receive_json(timeout=2))['state']
                self.assertTrue(s['guests'][0]['live'])
                for i,(command,args) in enumerate([('guest.admit',{'id':'alice'}),('preview.select',{'id':'alice'}),('production.cut',{})]):
                    await remote.send_json(dict(type='command',id=str(i),revision=s['revision'],command=command,args=args))
                    s=(await remote.receive_json())['state'];self.assertTrue((await remote.receive_json())['ok'])
                self.assertEqual(s['program'],'alice')
                self.assertEqual(e.frame('program'),rgb.raw[:3072])
                r=await client.get('/native/frame/program',headers={'Authorization':'Bearer '+token});self.assertEqual(r.status,200);self.assertEqual((await r.read())[:2],b'BM')
    async def test_real_native_record(self):
        e=Engine(LIB,32,32)
        with tempfile.TemporaryDirectory() as d:
            dest=str(Path(d)/'test.mkv');sink=Sink(32,32,dest)
            try:
                e.require('add','alice');rgb=C.create_string_buffer(bytes([90])*3072);audio=(C.c_int16*3200)(*([1234]*3200))
                e.require('video','alice',rgb,3072);e.require('preview','alice');e.require('cut');e.require('mix','alice',1.0,0)
                for _ in range(30):
                    e.require('video','alice',rgb,3072);e.require('audio','alice',audio,1600);e.call('tick');sink.push(e.frame('program'),e.audio('program'));await asyncio.sleep(1/30)
                await asyncio.to_thread(sink.close);self.assertFalse(sink.failed)
                out=await asyncio.to_thread(subprocess.check_output,['ffprobe','-v','error','-show_entries','stream=codec_type','-of','csv=p=0',dest],text=True)
                self.assertIn('video',out);self.assertIn('audio',out)
            finally:
                if sink.process.poll() is None:await asyncio.to_thread(sink.close)
                e.close()
