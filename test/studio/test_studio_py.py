"""studio/serve.py against a fake device in the same process. python3 -m unittest test/studio/test_studio_py.py"""
import http.client
import http.server
import importlib.util
import json
import re
import socket
import threading
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("studio", ROOT / "studio" / "serve.py")
studio = importlib.util.module_from_spec(spec)
spec.loader.exec_module(studio)


class FakeDevice(http.server.BaseHTTPRequestHandler):
    seen = []  # (method, path, headers, body)

    def _any(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        FakeDevice.seen.append((self.command, self.path, self.headers, body))
        out = b'{"error":"bounds"}'
        self.send_response(400)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    do_PUT = do_POST = do_GET = _any

    def log_message(self, *a):
        pass


def serve(server):
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()  # nothing listens here now
    return port


def request(port, method, path, body=None, headers=None):
    req = urllib.request.Request(f"http://127.0.0.1:{port}{path}", data=body, method=method, headers=headers or {})
    try:
        with urllib.request.urlopen(req, timeout=10) as r:
            return r.status, r.read()
    except urllib.error.HTTPError as e:
        with e:
            return e.code, e.read()


def raw(port, method, path, headers, body=b""):
    """A request with exactly these headers (no Host or Content-Length filled in)."""
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    c.putrequest(method, path, skip_host=True, skip_accept_encoding=True)
    for k, v in headers.items():
        c.putheader(k, v)
    c.endheaders(body)
    r = c.getresponse()
    out = (r.status, r.read())
    c.close()
    return out


class StudioServer(unittest.TestCase):
    def setUp(self):
        FakeDevice.seen = []
        self.dev = serve(http.server.ThreadingHTTPServer(("127.0.0.1", 0), FakeDevice))
        self.start(f"127.0.0.1:{self.dev.server_address[1]}")

    def start(self, host):
        self.srv = serve(studio.make_server(host, 0))
        self.port = self.srv.server_address[1]

    def tearDown(self):
        for s in (self.srv, self.dev):
            s.shutdown()
            s.server_close()

    def test_binds_loopback_only(self):
        self.assertEqual(self.srv.server_address[0], "127.0.0.1")

    def test_proxy_puts_screen(self):
        body = b'{"v":1,"bg":"#000000","items":[{"t":"clock","x":200,"y":86,"c":"#FFFFFF"}]}'
        status, out = request(self.port, "PUT", "/api/screen", body, {"Content-Type": "application/json"})
        self.assertEqual((status, out), (400, b'{"error":"bounds"}'))
        self.assertEqual(len(FakeDevice.seen), 1)
        method, path, headers, got = FakeDevice.seen[0]
        self.assertEqual((method, path, got), ("PUT", "/api/screen", body))
        self.assertEqual(headers.get("X-SmallTV"), "1")
        self.assertEqual(headers.get("Host"), f"127.0.0.1:{self.dev.server_address[1]}")

    def test_proxy_only_screen(self):
        for method, path in (("POST", "/update"), ("POST", "/api/settings"), ("PUT", "/update"),
                             ("PUT", "/api/settings"), ("GET", "/api/screen"), ("POST", "/api/screen")):
            status, _ = request(self.port, method, path, b"x=1")
            self.assertIn(status, (404, 405), f"{method} {path}")
        self.assertEqual(FakeDevice.seen, [])

    def test_proxy_only_exact_path(self):
        for path in ("/api/screen?x", "/api/screen/../update", "/api/screen/"):
            status, _ = request(self.port, "PUT", path, b'{"v":1}')
            self.assertEqual(status, 404, path)
        self.assertEqual(FakeDevice.seen, [])

    def test_content_length_checked(self):
        host = {"Host": f"127.0.0.1:{self.port}"}
        for n, want in (("-1", 400), ("abc", 400), ("5000", 413)):
            status, out = raw(self.port, "PUT", "/api/screen", {**host, "Content-Length": n})
            self.assertEqual(status, want, n)
            self.assertIn("error", json.loads(out))
        self.assertEqual(raw(self.port, "PUT", "/api/screen", host)[0], 400)  # no Content-Length
        self.assertEqual(FakeDevice.seen, [])

    def test_short_body_dropped(self):
        s = socket.create_connection(("127.0.0.1", self.port))
        s.sendall(f"PUT /api/screen HTTP/1.1\r\nHost: 127.0.0.1:{self.port}\r\nContent-Length: 10\r\n\r\n12345".encode())
        s.settimeout(10)
        t = time.monotonic()
        self.assertEqual(s.recv(100), b"")  # closed by the server's timeout, nothing sent on
        self.assertLess(time.monotonic() - t, 8)
        s.close()
        self.assertEqual(FakeDevice.seen, [])

    def test_wrong_host(self):
        for h in ("rebind.example:%d", "127.0.0.1", "localhost:1"):
            hv = h % self.port if "%d" in h else h
            for method, path in (("PUT", "/api/screen"), ("GET", "/")):
                status, out = raw(self.port, method, path, {"Host": hv, "Content-Length": "7"}, b'{"v":1}')
                self.assertEqual((status, out), (403, b'{"error":"host"}'), f"{hv} {method}")
        self.assertEqual(request(self.port, "GET", "/", headers={"Host": f"localhost:{self.port}"})[0], 200)
        self.assertEqual(FakeDevice.seen, [])

    def test_port_80_host_without_port(self):
        # A browser on http://127.0.0.1/ sends "Host: 127.0.0.1" (default port left out). Port 80 cannot be bound
        # here without root, so the server is told it is on 80 while it listens where the test put it.
        self.srv.server_address = ("127.0.0.1", 80)
        for hv in ("127.0.0.1", "localhost", "127.0.0.1:80"):
            self.assertEqual(raw(self.port, "GET", "/", {"Host": hv})[0], 200, hv)
        self.assertEqual(raw(self.port, "GET", "/", {"Host": "rebind.example"})[0], 403)

    def test_start_screen_is_chuva12(self):
        app = (ROOT / "studio" / "app.js").read_text()
        start = re.search(r"^const START = (.*?); // docs/screens/chuva12\.json$", app, re.M).group(1)
        self.assertEqual(start.encode(), (ROOT / "docs" / "screens" / "chuva12.json").read_bytes())

    def test_proxy_device_down(self):
        self.srv.shutdown()
        self.srv.server_close()
        self.start(f"127.0.0.1:{free_port()}")
        t = time.monotonic()
        status, out = request(self.port, "PUT", "/api/screen", b'{"v":1}')
        self.assertLess(time.monotonic() - t, 5)
        self.assertEqual(status, 502)
        self.assertIn("error", json.loads(out))

    def test_serves_static(self):
        status, out = request(self.port, "GET", "/")
        self.assertEqual(status, 200)
        self.assertEqual(out, (ROOT / "studio" / "index.html").read_bytes())


if __name__ == "__main__":
    unittest.main()
