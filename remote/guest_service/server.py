"""HTTPS guest-control gateway backed by the native JBS engine.
One gateway owns one in-memory engine. Never expose the raw native operator API.
"""
import argparse
import ctypes as C
import hmac
import json
import os
from pathlib import Path
import ssl
import time
from collections import deque
from http.server import BaseHTTPRequestHandler, HTTPServer

WEB = Path(__file__).resolve().parent / "web"
OPERATIONS = {"arrive": 0, "admit": 1, "green-room": 2, "disconnect": 3, "reject": 4}
STATES = ["invited", "green-room", "admitted", "disconnected", "rejected"]

class Config(C.Structure):
    _fields_ = [("struct_size", C.c_uint32), ("max_channels", C.c_uint32)]

class Guest(C.Structure):
    _fields_ = [("id", C.c_uint64), ("state", C.c_int), ("channel", C.c_uint32),
                ("permissions", C.c_uint32), ("display_name", C.c_char * 96)]
    def dto(self):
        return {"id": str(self.id), "state": STATES[self.state], "channel": self.channel,
                "permissions": self.permissions, "name": self.display_name.decode("utf-8", "replace")}

class Production(C.Structure):
    _fields_ = [("program_id", C.c_uint64), ("preview_id", C.c_uint64),
                ("program_has_frame", C.c_uint32), ("preview_has_frame", C.c_uint32)]
    def dto(self):
        return {"program_id": str(self.program_id) if self.program_id else None,
                "preview_id": str(self.preview_id) if self.preview_id else None,
                "program_has_frame": bool(self.program_has_frame),
                "preview_has_frame": bool(self.preview_has_frame)}

class AudioConfig(C.Structure):
    _fields_ = [("program_enabled", C.c_uint32), ("muted", C.c_uint32), ("gain", C.c_float),
                ("ifb_enabled", C.c_uint32), ("ifb_gain", C.c_float), ("duck_gain", C.c_float)]
    def dto(self):
        return {"program_enabled":bool(self.program_enabled),"muted":bool(self.muted),
                "gain":self.gain,"ifb_enabled":bool(self.ifb_enabled),
                "ifb_gain":self.ifb_gain,"duck_gain":self.duck_gain}

class AudioMeter(C.Structure):
    _fields_ = [("peak", C.c_float), ("rms", C.c_float), ("clipped_samples", C.c_uint32), ("fresh", C.c_uint32)]
    def dto(self):
        return {"peak":self.peak if self.fresh else None,"rms":self.rms if self.fresh else None,
                "clipped_samples":self.clipped_samples if self.fresh else None,"fresh":bool(self.fresh)}

class NativeError(Exception):
    def __init__(self, code):
        self.code = code

class Engine:
    def __init__(self, path, channels=32):
        self.lib = C.CDLL(str(Path(path).resolve()))
        self.engine = C.c_void_p()
        P, U, I, S = C.c_void_p, C.c_uint32, C.c_uint64, C.c_char_p
        signatures = {
            "engine_create": [C.POINTER(Config), C.POINTER(P)], "engine_start": [P],
            "engine_stop": [P], "engine_destroy": [P],
            "guest_create": [P, S, C.POINTER(I)], "guest_list": [P, C.POINTER(Guest), U, C.POINTER(U)],
            "guest_transition": [P, I, C.c_int], "guest_assign_channel": [P, I, U],
            "guest_set_permissions": [P, I, U], "guest_remove": [P, I],
            "invitation_issue": [P, I, U, C.POINTER(C.c_char)], "invitation_revoke": [P, I],
            "invitation_redeem": [P, S, C.POINTER(I)],
            "production_get": [P, C.POINTER(Production)], "production_select_preview": [P, I],
            "production_cut": [P], "production_clear_program": [P],
            "audio_configure": [P, I, C.POINTER(AudioConfig)],
            "audio_get": [P, I, C.POINTER(AudioConfig), C.POINTER(AudioMeter)],
            "audio_program_meter": [P, C.POINTER(AudioMeter)],
        }
        for name, args in signatures.items():
            f = getattr(self.lib, "jbs_" + name)
            f.argtypes = args
            f.restype = None if name == "engine_destroy" else C.c_int
        self.check(self.lib.jbs_engine_create(C.byref(Config(C.sizeof(Config), channels)), C.byref(self.engine)))
        try:
            self.check(self.lib.jbs_engine_start(self.engine))
        except Exception:
            self.lib.jbs_engine_destroy(self.engine)
            raise

    @staticmethod
    def check(code):
        if code: raise NativeError(code)

    def call(self, name, *args):
        self.check(getattr(self.lib, "jbs_" + name)(self.engine, *args))

    def close(self):
        if self.engine:
            self.lib.jbs_engine_stop(self.engine)
            self.lib.jbs_engine_destroy(self.engine)
            self.engine = None

    def list(self):
        rows = (Guest * 512)()
        n = C.c_uint32()
        self.call("guest_list", rows, 512, C.byref(n))
        return [rows[i].dto() for i in range(n.value)]

    def audio_guest(self, guest_id):
        config, meter = AudioConfig(), AudioMeter()
        self.call("audio_get", guest_id, C.byref(config), C.byref(meter))
        return {"id":str(guest_id),"config":config.dto(),"meter":meter.dto()}

    def audio_configure(self, guest_id, config):
        self.call("audio_configure",guest_id,C.byref(AudioConfig(**config)))
        return self.audio_guest(guest_id)

    def audio(self, rows=None):
        rows=self.list() if rows is None else rows
        meter=AudioMeter()
        self.call("audio_program_meter",C.byref(meter))
        return {"sample_rate":48000,"block_samples":480,"program_meter":meter.dto(),
                "channels":[self.audio_guest(int(g["id"])) for g in rows if g["state"]=="admitted" and g["channel"]]}

    def production(self):
        out = Production()
        self.call("production_get", C.byref(out))
        return out.dto()

    def create(self, name):
        out = C.c_uint64()
        self.call("guest_create", name.encode("utf-8"), C.byref(out))
        return {"id": str(out.value)}

    def issue(self, guest_id, ttl):
        out = C.create_string_buffer(65)
        self.call("invitation_issue", guest_id, ttl, out)
        return {"token": out.value.decode("ascii"), "expires_in": ttl}

    def redeem(self, token):
        out = C.c_uint64()
        self.call("invitation_redeem", token.encode("ascii"), C.byref(out))
        return {"id": str(out.value), "state": "green-room"}

def integer(value, minimum, maximum):
    if type(value) is not int or not minimum <= value <= maximum:
        raise ValueError("invalid integer")
    return value

class GuestServer(HTTPServer):
    def __init__(self, addr, engine, operator_token):
        self.engine = engine
        self.operator_token = operator_token.encode("ascii")
        self.redeem_requests = deque()
        super().__init__(addr, Handler)
    def get_request(self):
        sock, addr = super().get_request()
        sock.settimeout(5)
        return sock, addr

class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"
    def log_message(self, *args): pass  # No token-bearing request logs.
    def send_payload(self, status, data, content_type="application/json"):
        body = json.dumps(data).encode() if content_type == "application/json" else data
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", "default-src 'self'; script-src 'self'; style-src 'self'; media-src 'self' blob:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'")
        self.end_headers()
        self.wfile.write(body)
    def authorized(self):
        got = self.headers.get("Authorization", "").encode("utf-8")
        return hmac.compare_digest(got, b"Bearer " + self.server.operator_token)
    def read_json(self):
        if self.headers.get("Transfer-Encoding") or self.headers.get_content_type() != "application/json":
            raise ValueError("JSON required")
        n = int(self.headers.get("Content-Length", "0"))
        if not 0 < n <= 4096: raise ValueError("invalid body size")
        data = json.loads(self.rfile.read(n))
        if not isinstance(data, dict): raise ValueError("object required")
        return data
    def do_GET(self):
        if self.path == "/api/guests":
            if not self.authorized(): return self.send_payload(401, {"error":"unauthorized"})
            return self.send_payload(200, {"guests": self.server.engine.list()})
        routes = {"/":("controller.html","text/html; charset=utf-8"), "/guest":("guest.html","text/html; charset=utf-8"),
                  "/controller.js":("controller.js","text/javascript"), "/guest.js":("guest.js","text/javascript"),
                  "/style.css":("style.css","text/css")}
        if self.path not in routes: return self.send_payload(404, {"error":"not found"})
        filename, mime = routes[self.path]
        return self.send_payload(200, (WEB / filename).read_bytes(), mime)
    def do_POST(self):
        e = self.server.engine
        try:
            if self.path == "/api/invitations/redeem":
                now = time.monotonic()
                q = self.server.redeem_requests
                while q and q[0] <= now - 60: q.popleft()
                if len(q) >= 120: return self.send_payload(429, {"error":"try again later"})
                q.append(now)
                token = self.read_json().get("token")
                if not isinstance(token, str) or len(token) != 64 or any(c not in "0123456789abcdef" for c in token):
                    return self.send_payload(404, {"error":"invalid or expired invitation"})
                return self.send_payload(200, e.redeem(token))
            if not self.authorized(): return self.send_payload(401, {"error":"unauthorized"})
            data = self.read_json()
            if self.path == "/api/guests":
                name = data.get("name")
                if not isinstance(name,str) or not name.strip() or "\0" in name or len(name.encode("utf-8")) > 95:
                    raise ValueError("invalid name")
                return self.send_payload(201,e.create(name))
            parts = self.path.split("/")
            if len(parts)!=5 or parts[:3]!=["","api","guests"] or not parts[3].isascii() or not parts[3].isdigit():
                return self.send_payload(404, {"error":"not found"})
            guest_id = integer(int(parts[3]),1,2**64-1)
            action = parts[4]
            if action in OPERATIONS: e.call("guest_transition",guest_id,OPERATIONS[action])
            elif action == "channel": e.call("guest_assign_channel",guest_id,integer(data.get("channel"),0,512))
            elif action == "permissions": e.call("guest_set_permissions",guest_id,integer(data.get("permissions"),0,63))
            elif action == "remove": e.call("guest_remove",guest_id)
            elif action == "invite": return self.send_payload(201,e.issue(guest_id,integer(data.get("ttl",3600),1,86400)))
            elif action == "revoke": e.call("invitation_revoke",guest_id)
            else: return self.send_payload(404, {"error":"not found"})
            return self.send_payload(200, {"ok":True})
        except (ValueError, UnicodeError, TypeError, OverflowError):
            return self.send_payload(400, {"error":"invalid request"})
        except NativeError as exc:
            status = {1:400,2:409,3:500,4:404,5:409,6:409}.get(exc.code,500)
            return self.send_payload(status, {"error":"invalid or expired invitation" if self.path=="/api/invitations/redeem" else "operation rejected", "code":exc.code})

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--library",required=True)
    p.add_argument("--cert",required=True)
    p.add_argument("--key",required=True)
    p.add_argument("--bind",default="127.0.0.1")
    p.add_argument("--port",type=int,default=8443)
    p.add_argument("--channels",type=int,default=32)
    args=p.parse_args()
    token=os.environ.get("JBS_OPERATOR_TOKEN","")
    if len(token)<43 or not token.isascii() or any(c not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_" for c in token):
        p.error("Set JBS_OPERATOR_TOKEN to a random URL-safe token of at least 43 characters")
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version=ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(args.cert,args.key)
    engine=Engine(args.library,args.channels)
    try:
        with GuestServer((args.bind,args.port),engine,token) as server:
            # Wrap individual accepted sockets after imposing a handshake timeout.
            original=server.get_request
            def tls_request():
                sock,addr=original()
                try: return ctx.wrap_socket(sock,server_side=True),addr
                except Exception:
                    sock.close()
                    raise
            server.get_request=tls_request
            print(f"JBS guest control listening on https://{args.bind}:{args.port}")
            server.serve_forever()
    except KeyboardInterrupt: pass
    finally: engine.close()

if __name__=="__main__": main()
