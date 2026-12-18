"""TLS WebSocket signaling probe for the native JBS XMPP engine.

This tool tests signaling only; it deliberately rejects Jingle media offers.
It never logs raw XML or candidate/credential data. Requires aiohttp.
"""
import argparse
import asyncio
import ctypes as C
import ssl
from urllib.parse import urlsplit
from aiohttp import ClientSession, ClientTimeout, TraceConfig, WSMsgType

MAX_FRAME = 65536
JOINED, OFFER, ICE, ADD, REMOVE, TERMINATE, LEFT, RETRY = range(1, 9)

class Config(C.Structure):
    _fields_ = [(key, C.c_char_p) for key in (
        "domain", "room", "nick", "focus_component", "focus_nick", "focus_jid")]

class Output(C.Structure):
    _fields_ = [("event", C.c_int), ("size", C.c_uint32), ("frame", C.c_char * MAX_FRAME)]

class Native:
    def __init__(self, library, config):
        self.lib = C.CDLL(library)
        P, U, O = C.c_void_p, C.c_uint32, C.POINTER(Output)
        signatures = {"create": [C.POINTER(Config), C.POINTER(P)], "destroy": [P],
                      "open": [P, U, O], "receive": [P, C.c_char_p, U, O],
                      "retry_focus": [P, O], "reply": [P, U, O], "close": [P, O]}
        for name, args in signatures.items():
            f = getattr(self.lib, "jbs_xmpp_" + name)
            f.argtypes, f.restype = args, None if name == "destroy" else C.c_int
        self.lib.jbs_jingle_offer_sdp.argtypes = [C.c_char_p, U, C.c_void_p, U, C.POINTER(U)]
        self.lib.jbs_jingle_offer_sdp.restype = C.c_int
        self.handle = P()
        if self.lib.jbs_xmpp_create(C.byref(config), C.byref(self.handle)):
            raise ValueError("Invalid XMPP configuration")

    def call(self, name, *args):
        out = Output()
        result = getattr(self.lib, "jbs_xmpp_" + name)(self.handle, *args, C.byref(out))
        if result:
            raise RuntimeError(f"Native signaling operation {name} failed ({result})")
        return out.event, bytes(out.frame[:out.size]).decode("utf-8")

    def valid_offer(self, data):
        # Convert into a bounded, temporary SDP buffer; never print credentials.
        required = C.c_uint32()
        sdp = C.create_string_buffer(131072)
        result = self.lib.jbs_jingle_offer_sdp(data, len(data), sdp, len(sdp), C.byref(required))
        C.memset(sdp, 0, len(sdp))
        return result == 0 and required.value > 1

    def destroy(self):
        self.lib.jbs_xmpp_destroy(self.handle)

async def probe(library, config, url, *, ca_file=None, timeout=30, offer_wait=0):
    parsed = urlsplit(url)
    if parsed.scheme != "wss" or not parsed.hostname or parsed.username is not None or parsed.password is not None or parsed.fragment:
        raise ValueError("A wss:// URL without credentials or fragment is required")
    if timeout <= 0 or offer_wait < 0:
        raise ValueError("Invalid timeout")
    tls = ssl.create_default_context(cafile=ca_file)
    trace = TraceConfig()
    async def no_redirect(*_):
        raise RuntimeError("WebSocket redirects are disabled")
    trace.on_request_redirect.append(no_redirect)
    native = Native(library, config)
    joined = False
    rejected = 0
    valid_offers = 0
    try:
        async with ClientSession(timeout=ClientTimeout(total=timeout), trace_configs=[trace]) as client:
            async with asyncio.timeout(timeout):
                async with client.ws_connect(url, protocols=("xmpp",), ssl=tls, max_msg_size=MAX_FRAME) as ws:
                    if ws.protocol != "xmpp":
                        raise RuntimeError("Server did not negotiate xmpp WebSocket subprotocol")
                    async def send(result):
                        event, frame = result
                        if frame:
                            await ws.send_str(frame)
                        return event
                    await send(native.call("open", 1))
                    deadline = None
                    while True:
                        try:
                            if deadline is None:
                                message = await ws.receive()
                            else:
                                message = await asyncio.wait_for(ws.receive(), max(0, deadline-asyncio.get_running_loop().time()))
                        except asyncio.TimeoutError:
                            if deadline is not None:
                                break
                            raise
                        if message.type != WSMsgType.TEXT:
                            if message.type in (WSMsgType.CLOSE, WSMsgType.CLOSED):
                                break
                            raise RuntimeError("Non-text XMPP frame or WebSocket error")
                        data = message.data.encode("utf-8")
                        event = await send(native.call("receive", data, len(data)))
                        if event == RETRY:
                            await asyncio.sleep(1)
                            await send(native.call("retry_focus"))
                        elif event == JOINED:
                            joined = True
                            if not offer_wait:
                                break
                            deadline = asyncio.get_running_loop().time() + offer_wait
                        elif event in (OFFER, ICE, ADD, REMOVE, TERMINATE):
                            if event == OFFER and native.valid_offer(data):
                                valid_offers += 1
                            await send(native.call("reply", 0))
                            rejected += 1
                        elif event == LEFT:
                            if not joined:
                                raise RuntimeError("XMPP stream closed before room join")
                            return {"room_joined": joined, "jingle_rejected": rejected, "valid_offers": valid_offers}
                    if not joined:
                        raise RuntimeError("WebSocket closed before room join")
                    if not ws.closed:
                        await send(native.call("close"))
                    return {"room_joined": joined, "jingle_rejected": rejected, "valid_offers": valid_offers}
    finally:
        native.destroy()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("library", "url", "domain", "room", "nick", "focus-component", "focus-jid"):
        p.add_argument("--" + name, required=True)
    p.add_argument("--focus-nick", default="focus")
    p.add_argument("--ca-file")
    p.add_argument("--timeout", type=float, default=30)
    p.add_argument("--offer-wait", type=float, default=0)
    a = p.parse_args()
    c = Config(*(s.encode("ascii") for s in (a.domain,a.room,a.nick,a.focus_component,a.focus_nick,a.focus_jid)))
    try:
        print(asyncio.run(probe(a.library, c, a.url, ca_file=a.ca_file, timeout=a.timeout, offer_wait=a.offer_wait)))
    except Exception as exc:
        # Exception text may include a URL query token; report only type.
        p.exit(1, f"Signaling probe failed: {type(exc).__name__}\n")

if __name__ == "__main__":
    main()
