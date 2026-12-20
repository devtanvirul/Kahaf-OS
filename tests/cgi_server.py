"""Test-only TLS terminator for the native CGI, with the existing loopback binding."""
from email.parser import BytesParser
import signal
import subprocess
import sys
from pathlib import Path

import server

root = Path(sys.argv[1])
server.ROOT = root / "package/src/panel"


class NativeHandler(server.Handler):
    def do_POST(self):
        if not self.local() or "Transfer-Encoding" in self.headers:
            return self.reply(403, {})
        for key in ("Content-Length", "Content-Type", "Cookie", "Origin", "X-Kahaf-CSRF"):
            if len(self.headers.get_all(key, [])) > 1:
                return self.reply(400, {})
        length = self.headers.get("Content-Length", "")
        if not length.isdecimal() or len(length) > 3 or int(length) > 256:
            return self.reply(400, {})
        env = dict(HTTPS="on", SERVER_PORT=str(self.server.server_port),
                   REMOTE_ADDR=self.client_address[0], SERVER_ADDR=self.connection.getsockname()[0],
                   HTTP_HOST=self.headers["Host"], HTTP_ORIGIN=self.headers.get("Origin", ""),
                   HTTP_COOKIE=self.headers.get("Cookie", ""),
                   HTTP_X_KAHAF_CSRF=self.headers.get("X-Kahaf-CSRF", ""),
                   REQUEST_METHOD="POST", REQUEST_URI=self.path, CONTENT_LENGTH=length,
                   CONTENT_TYPE=self.headers.get("Content-Type", ""))
        raw = subprocess.check_output([root / "panel.cgi"], env=env,
                                      input=self.rfile.read(int(length)), timeout=32)
        head, body = raw.split(b"\r\n\r\n", 1)
        fields = BytesParser().parsebytes(head)
        self.send_response(int(fields["Status"].split()[0]))
        for k, v in fields.items():
            if k != "Status":
                self.send_header(k, v)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


server.Handler = NativeHandler
signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
server.serve(root, 0, "panel")
