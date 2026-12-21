"""Direct HTTP in the isolated labcust namespace. No TLS interception."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import ipaddress
import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import signal
import time

HOST = "192.0.2.1:8080"
ORIGIN = "http://" + HOST
pending = {}


def observed(peer):
    # The lab input firewall independently enforces the MAC/IP pairs.
    # Never use a neighbor table alone as production identity.
    with open("/proc/net/arp", encoding="ascii") as table:
        for row in table:
            cols = row.split()
            if len(cols)==6 and cols[0]==peer and cols[5]=="labcust" and int(cols[2],16)&2:
                return ipaddress.IPv4Address(peer).packed + bytes.fromhex(cols[3].replace(":",""))
    return None


class Portal(BaseHTTPRequestHandler):
    def handle(self):
        self.connection.settimeout(3)
        signal.alarm(6)
        try:
            super().handle()
        except TimeoutError:
            pass
        finally:
            signal.alarm(0)

    def log_message(self,*args):
        pass

    def reply(self,status,body=b""):
        self.send_response_only(status)
        self.send_header("Content-Type","text/html; charset=utf-8")
        self.send_header("Content-Length",str(len(body)))
        self.send_header("Cache-Control","no-store")
        self.send_header("Connection","close")
        if status==303:
            self.send_header("Location","/")
        self.send_header("X-Frame-Options","DENY")
        self.send_header("X-Content-Type-Options","nosniff")
        self.send_header("Referrer-Policy","no-referrer")
        self.end_headers()
        self.close_connection=True
        if body:
            self.wfile.write(body)

    def dispatch(self):
        ack = self.command=="POST"
        if self.path!=("/ack" if ack else "/"):
            return self.reply(404)
        if (self.headers.get_all("Host")!=[HOST] or "Transfer-Encoding" in self.headers
                or "Expect" in self.headers or "Authorization" in self.headers
                or self.headers.get_all("Content-Length",[])!= (["38"] if ack else [])):
            return self.reply(400)
        peer=self.client_address[0]
        key=observed(peer)
        if not key or len(key)!=10:
            return self.reply(403)
        old=b""
        if ack:
            if (self.headers.get_all("Origin")!=[ORIGIN] or
                    self.headers.get_all("Content-Type")!=["application/x-www-form-urlencoded"]):
                return self.reply(403)
            body=self.rfile.read(38)
            token,deadline,old=pending.get(key,(b"",0,b""))
            if time.monotonic()>=deadline or not secrets.compare_digest(body,b"token="+token):
                return self.reply(403)
            del pending[key]
        result=subprocess.run([self.server.worker],input=bytes([ack])+key+old,
                              stdout=subprocess.PIPE,timeout=4)
        if result.returncode:
            return self.reply({2:403,3:303 if ack else 204}.get(result.returncode,503))
        size,sep,data=result.stdout.partition(b"\n")
        if not sep or not size.isdigit() or not 0<=int(size)<=1024 or len(data)<=int(size):
            return self.reply(503)
        context,html=data[:int(size)],data[int(size):]
        pending.pop(key,None)
        if context:
            html=html.replace(b"form-action 'none'",b"form-action 'self'")
            if len(pending)>=128:
                del pending[next(iter(pending))]
            token=secrets.token_hex(16).encode("ascii")
            pending[key]=(token,time.monotonic()+120,context)
            form=(b'<form method="post" action="/ack"><input type="hidden" name="token" value="'+
                  token+b'"><button type="submit">'+"বুঝেছি".encode()+b'</button></form>')
            html=html.replace(b"</main>",form+b"</main>")
        self.reply(200,html)

    def do_GET(self):
        try:
            self.dispatch()
        except (OSError,ValueError,subprocess.TimeoutExpired):
            self.reply(503)

    do_POST=do_GET


if __name__=="__main__":
    if (len(sys.argv)!=2 or os.geteuid()==0 or {name for _,name in socket.if_nameindex()}!=
            {"lo","labcust","labwan","personal","management"} or Path.cwd().stat().st_mode&0o077):
        raise SystemExit("private isolated non-root state required")
    def deadline(*args):
        raise TimeoutError
    signal.signal(signal.SIGALRM,deadline)
    with HTTPServer(("192.0.2.1",8080),Portal,bind_and_activate=False) as server:
        server.worker=Path(sys.argv[1]).resolve(strict=True)
        server.socket.setsockopt(socket.SOL_SOCKET,socket.SO_BINDTODEVICE,b"labcust\0")
        server.server_bind()
        server.server_activate()
        server.serve_forever()
