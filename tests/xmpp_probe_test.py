"""Loopback WSS fixture exercising the actual native signaling API over TLS."""
import asyncio
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
from aiohttp import web
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from xmpp_probe import Config, probe

OPEN = "<open xmlns='urn:ietf:params:xml:ns:xmpp-framing' from='meet.test' version='1.0'/>"
FEATURES = "<features xmlns='http://etherx.jabber.org/streams'><mechanisms xmlns='urn:ietf:params:xml:ns:xmpp-sasl'><mechanism>ANONYMOUS</mechanism></mechanisms></features>"
BIND = "<features xmlns='http://etherx.jabber.org/streams'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'/></features>"

async def main(lib, openssl):
    completed = asyncio.Event()
    async def handler(request):
        ws = web.WebSocketResponse(protocols=("xmpp",))
        await ws.prepare(request)
        async def exchange(expected, *messages):
            assert expected in (await ws.receive()).data
            for m in messages:
                await ws.send_str(m)
        await exchange("<open", OPEN, FEATURES)
        await exchange("ANONYMOUS", "<success xmlns='urn:ietf:params:xml:ns:xmpp-sasl'/>")
        await exchange("<open", OPEN, BIND)
        await exchange("jbs-bind", "<iq xmlns='jabber:client' type='result' id='jbs-bind'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'><jid>anon@meet.test/res</jid></bind></iq>")
        await exchange("jbs-focus-1", "<iq xmlns='jabber:client' type='result' id='jbs-focus-1' from='focus.meet.test'><conference xmlns='http://jitsi.org/protocol/focus' ready='true'/></iq>")
        await exchange("<presence", "<presence xmlns='jabber:client' from='show@conference.meet.test/focus'><x xmlns='http://jabber.org/protocol/muc#user'><item jid='focus@auth.meet.test/res' role='moderator'/></x></presence>", "<presence xmlns='jabber:client' from='show@conference.meet.test/studio'><x xmlns='http://jabber.org/protocol/muc#user'><status code='110'/></x></presence>", "<iq xmlns='jabber:client' type='set' from='show@conference.meet.test/focus' id='offer'><jingle xmlns='urn:xmpp:jingle:1' action='session-initiate' sid='s'><content creator='initiator' name='audio'><description xmlns='urn:xmpp:jingle:apps:rtp:1' media='audio'><payload-type id='111' name='opus' clockrate='48000' channels='2'/><rtcp-mux/></description><transport xmlns='urn:xmpp:jingle:transports:ice-udp:1' ufrag='abcd' pwd='abcdefghijklmnopqrstuv'><fingerprint xmlns='urn:xmpp:jingle:apps:dtls:0' hash='sha-256' setup='actpass'>AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB:AB</fingerprint></transport></content></jingle></iq>")
        await exchange("service-unavailable", "<close xmlns='urn:ietf:params:xml:ns:xmpp-framing'/>")
        assert "<close" in (await ws.receive()).data
        completed.set()
        await ws.close()
        return ws
    with tempfile.TemporaryDirectory() as d:
        cert, key = str(Path(d)/"cert.pem"), str(Path(d)/"key.pem")
        subprocess.run([openssl,"req","-x509","-newkey","rsa:2048","-nodes","-days","1","-subj","/CN=localhost","-addext","subjectAltName=DNS:localhost,IP:127.0.0.1","-keyout",key,"-out",cert],check=True,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        tls=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);tls.load_cert_chain(cert,key)
        app=web.Application();app.router.add_get("/xmpp-websocket",handler)
        runner=web.AppRunner(app);await runner.setup()
        site=web.TCPSite(runner,"127.0.0.1",0,ssl_context=tls);await site.start()
        port=runner.addresses[0][1];url=f"wss://127.0.0.1:{port}/xmpp-websocket"
        c=Config(b"meet.test",b"show@conference.meet.test",b"studio",b"focus.meet.test",b"focus",b"focus@auth.meet.test")
        try:
            try:
                await probe(lib,c,url,timeout=5)
            except ssl.SSLCertVerificationError:
                pass
            else:
                raise AssertionError("Untrusted certificate accepted")
            assert await probe(lib,c,url,ca_file=cert,timeout=5,offer_wait=2)=={"room_joined":True,"jingle_rejected":1,"valid_offers":1}
            await asyncio.wait_for(completed.wait(),2)
        finally:
            await runner.cleanup()
    print("TLS WebSocket signaling fixture passed")

if __name__=="__main__": asyncio.run(main(sys.argv[1],sys.argv[2]))
