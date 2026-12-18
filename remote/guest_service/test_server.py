"""Loopback-only HTTP test of gateway routing and native ABI; production uses TLS."""
import json
import sys
import threading
import urllib.request
import urllib.error
from server import Engine, GuestServer

def main():
    token="a"*43
    engine=Engine(sys.argv[1],2)
    with GuestServer(("127.0.0.1",0),engine,token) as server:
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        base="http://127.0.0.1:"+str(server.server_port)
        def call(path, body=None, auth=True, expected=200):
            headers={"Authorization":"Bearer "+token} if auth else {}
            if body is not None: headers["Content-Type"]="application/json"
            req=urllib.request.Request(base+path,data=None if body is None else json.dumps(body).encode(),headers=headers)
            try:
                with urllib.request.urlopen(req,timeout=3) as response:
                    assert response.status==expected,(path,response.status)
                    return json.load(response)
            except urllib.error.HTTPError as e:
                assert e.code==expected,(path,e.code,expected)
                return json.load(e)
        try:
            call("/api/guests",auth=False,expected=401)
            call("/api/guests",{"name":"unauthorized"},auth=False,expected=401)
            guest=call("/api/guests",{"name":"Remote guest"},expected=201)["id"]
            path="/api/guests/"+guest
            call(path+"/admit",{},expected=409)
            invite=call(path+"/invite",{"ttl":60},expected=201)["token"]
            call("/api/invitations/redeem",{"token":invite},auth=False)
            call("/api/invitations/redeem",{"token":invite},auth=False,expected=404)
            assert call("/api/guests")["guests"][0]["state"]=="green-room"
            call(path+"/admit",{})
            call(path+"/channel",{"channel":2})
            call(path+"/permissions",{"permissions":9})
            g=call("/api/guests")["guests"][0]
            assert g["channel"]==2 and g["permissions"]==9 and g["state"]=="admitted"
            call(path+"/disconnect",{})
            assert call("/api/guests")["guests"][0]["channel"]==0
            call(path+"/remove",{})
            assert call("/api/guests")["guests"]==[]
            print("remote guest API test passed")
        finally:
            server.shutdown();thread.join()
    engine.close()
if __name__=="__main__":main()
