"""Drive the real isolated mode listener while the namespace checks packets."""
from pathlib import Path
import http.client
import json
import ssl
import subprocess
import sys
import time
from urllib.parse import urlsplit

root = Path(sys.argv[1])
secret = sys.stdin.buffer.read()
assert len(secret)==48
tls = ssl.create_default_context(cafile=str(root/"server.crt"))
listener = subprocess.Popen([root/"controls","lo","-","127.0.0.1"],stdout=subprocess.PIPE,text=True)
headers = {"Content-Type":"application/octet-stream"}


def post(path,body):
    c = http.client.HTTPSConnection("127.0.0.1",urlsplit(origin).port,context=tls,timeout=15)
    try:
        c.request("POST","/api/"+path,body,headers)
        r = c.getresponse()
        data = r.read()
        assert r.status==200, (path,r.status)
        if path=="login":
            headers["Cookie"] = r.getheader("Set-Cookie").split(";")[0]
        return json.loads(data)
    finally:
        c.close()


try:
    origin = listener.stdout.readline().strip()
    assert origin.startswith("https://127.0.0.1:")
    headers["Origin"] = origin
    headers["X-Kahaf-CSRF"] = post("login",secret)["csrf"]
    assert post("mode","-")=={"revision":"2","mode":0}
    assert post("change","2,1")=={}
    assert post("mode","-")=={"revision":"3","mode":1}
    assert post("change","2,1")=={"result":"stale"}
    (root/"opened").touch(exist_ok=False)
    for _ in range(600):
        if (root/"verified").exists():
            break
        time.sleep(.05)
    else:
        raise AssertionError("Missing packet checks")
    assert post("change","3,0")=={}
    assert post("mode","-")=={"revision":"4","mode":0}
    assert post("logout","-")=={}
finally:
    listener.terminate()
    listener.wait(timeout=5)
