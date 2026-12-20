# cd relay && python3 -m unittest test_relay.py — the relay against a fake upstream on 127.0.0.1 (401, bad JSON, a cut body,
# a fake adsb.lol / adsb.fi). Time is the injected clock; a slow or silent peer is a fake that times out or waits for
# the test, never a real timeout. Made-up places only.
import io, json, os, sys, tempfile, threading, unittest, urllib.request
from unittest import mock
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import relay  # noqa: E402

CALLS = []


def plane(lat, lon, alt=2000, f="TST1"):
    return {"flight": f + "  ", "lat": lat, "lon": lon, "alt_baro": alt, "gs": 150.4, "track": 90.2, "t": "A320"}


class Up(BaseHTTPRequestHandler):
    def do_GET(self):
        CALLS.append((self.path, self.headers.get("x-api-key")))
        p = self.path
        if p.startswith("/401") or (p.startswith("/v2/") and self.headers.get("x-api-key") == "bad"):
            return self.send(401, b'{"error":"invalid api key"}')
        if p.startswith("/bad"): return self.send(200, b"{not json")
        if p.startswith("/cut"):   # chunked, then the connection drops mid-body (seen from CoinGecko, 11-20)
            self.send_response(200); self.send_header("transfer-encoding", "chunked"); self.end_headers()
            self.wfile.write(b"1000\r\n" + b"x" * 10); self.wfile.flush(); self.close_connection = True
            return
        if p.startswith("/ok"):
            return self.send(200, json.dumps({"p": [[0, 100.0], [1, 150.0], [2, 125.0]], "now": {"v": 42.4}}).encode())
        if p.startswith("/v2/point/"):
            lat, lon = map(float, p.split("/")[3:5])
            return self.send(200, json.dumps({"ac": [plane(lat + 0.02, lon, f="NET1"), plane(lat, lon + 0.01, 9000)]}).encode())
        if p.startswith("/429/"): return self.send(429, b"1w requests window")
        if p.startswith("/api/v3/"): return self.send(403, b"forbidden")
        self.send(404, b"")

    def send(self, code, body):
        self.send_response(code)
        self.send_header("content-length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a): pass


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.srv = ThreadingHTTPServer(("127.0.0.1", 0), Up)
        threading.Thread(target=cls.srv.serve_forever, daemon=True).start()
        cls.base = "http://127.0.0.1:%d" % cls.srv.server_address[1]

    @classmethod
    def tearDownClass(cls):
        cls.srv.shutdown(); cls.srv.server_close()

    def make(self, adapters, **env):
        d = tempfile.mkdtemp()
        os.mkdir(os.path.join(d, "adapters"))
        for a in adapters:
            json.dump(a, open(os.path.join(d, "adapters", a["name"] + ".json"), "w"))
        e = {"RELAY_TOKEN": "t0k3n-test", "ADSBLOL_BASE": self.base, "ADSBFI_BASE": self.base, **env}
        self.now = [1000.0]
        return relay.Relay(d, e, clock=lambda: self.now[0])

    def plain(self, name, path, **kw):
        return {"name": name, "url": self.base + path, "out": {"l": "Test", "t": {"path": "$.now.v", "dec": 1},
                "c": {"path": "$.p[*][1]", "expr": "(last-first)/first*100", "dec": 0, "suf": "%", "sign": True},
                "d": "$.p[*][1]"}, **kw}

    def get(self, r, path, q=""):
        return r.handle(path, "k=t0k3n-test" + q)

    # --- reshaping ---
    def test_path_and_transform(self):
        doc = {"a": {"b": [1, 2, {"c": "x"}]}, "r": {"d1": {"K": 1}, "d2": {"K": 3}}}
        self.assertEqual(relay.path_get(doc, "$.a.b[-1].c"), "x")
        self.assertEqual(relay.path_get(doc, "$.r[*].K"), [1, 3])
        self.assertIsNone(relay.path_get(doc, "$.a.zz[3]"))
        f = relay.transform({"p": [10, 20, 30], "q": 1234.5, "n": "bitcoin news"},
                            {"k": "bar", "t": {"path": "$.q", "pre": "$", "dec": 0}, "d": {"path": "$.p", "base": 20, "axis": True},
                             "m": "$.n", "l": "x" * 40, "u": "ug/m3"})
        self.assertEqual(f, {"k": "bar", "t": "$1,234", "d": ["0080ff"], "b": "128", "r": "10|30", "m": "BITCOIN NEWS",
                             "l": "X" * 11, "u": "UG/M3"})
        with self.assertRaises(ValueError): relay.transform({}, {"k": "pizza"})
        with self.assertRaises(ValueError): relay.transform({}, {"s": "$.p"})   # the old key: refused, not ignored

    def test_rows_resample_ohlc_grid(self):
        self.assertEqual(relay.resample(list(range(8)), 4), [0.5, 2.5, 4.5, 6.5])
        self.assertEqual(relay.resample([1, 5, 2, 7], 2, "max"), [5, 7])
        self.assertEqual(relay.ohlc([1, 5, 2, 7, 3, 4], 2), [[1, 7], [5, 7], [1, 3], [2, 4]])
        f = relay.transform({"p": [1, 5, 2, 7, 3, 4]}, {"d": {"ohlc": "$.p", "n": 2}})
        self.assertEqual(len(f["d"]), 4)                      # o, h, l, c on one scale (1..7)
        self.assertEqual(f["d"][1], "aaff")                   # highs 5, 7
        # a 3 x 2 grid given down the columns (2 values a column) is stored row after row
        f = relay.transform({"p": [0, 1, 2, 3, 4, 5]}, {"d": {"path": "$.p", "grid": [3, 2], "order": "col", "min": 0, "max": 5}})
        self.assertEqual((f["g"], f["d"]), ("3", ["0066cc3399ff"]))   # one row; the device cuts it every g
        # several rows share one scale, a short row is padded with the low end
        f = relay.transform({"a": [0, 10], "b": [5]}, {"d": [{"path": "$.a"}, {"path": "$.b"}]})
        self.assertEqual(f["d"], ["00ff", "8000"])
        # a table: left; right rows
        f = relay.transform({"v": [3, 9]}, {"m": {"table": [["low", {"path": "$.v", "expr": "min"}], ["now", "$.v"], ["x", "ok"]]}})
        self.assertEqual(f["m"], "LOW;3|NOW;9|X;OK")

    def test_expr_refuses_names_and_calls(self):
        self.assertEqual(relay.expr("x*1.8+32", {"x": 10}), 50)
        for bad in ("__import__('os')", "y+1", "x.real"):
            with self.assertRaises(ValueError): relay.expr(bad, {"x": 1})

    def test_body_is_capped_and_text_cleaned(self):
        body = relay.device_body({"l": "A", "m": "Z" * 95, "d": ["ff" * 240] * 4}, age=5)
        self.assertLessEqual(len(body.encode()), relay.MAX_BODY)
        self.assertTrue(body.startswith("l=A\nm=Z"))   # whole lines: the rows that do not fit are left out
        self.assertEqual(body.count("d="), 1)
        self.assertEqual(relay.clean("é한1:2 ~", 15), "1:2")

    # --- plain adapters: the schedule fills the cache, the device reads it ---
    def test_token_required(self):
        r = self.make([self.plain("ok", "/ok")])
        self.assertEqual(r.handle("/d/ok", "k=wrong")[0], 403)
        self.assertEqual(r.handle("/d/ok", "")[0], 403)
        self.assertEqual(self.make([self.plain("ok", "/ok")], RELAY_TOKEN="")
                         .handle("/d/ok", "k=")[0], 403)   # no token set: nobody
        self.assertEqual(r.handle("/d/ok", "k=%C3%A9")[0], 403)   # a non-ASCII token: 403, not a crash

    # --- the HTTP server in front of handle() ---
    def test_lan_clients_only(self):
        for ip in ("127.0.0.1", "10.1.2.3", "172.16.0.9", "192.168.0.20", "::1", "fd00::5"):
            self.assertTrue(relay.lan_client(ip), ip)
        for ip in ("8.8.8.8", "1.1.1.1", "2606:4700::1111", "not an ip"):
            self.assertFalse(relay.lan_client(ip), ip)

    def test_server_caps_the_request_line(self):
        import socket
        srv = relay.make_server(self.make([self.plain("ok", "/ok")]), 0)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close); self.addCleanup(srv.shutdown)
        port = srv.server_address[1]
        def ask(raw):
            with socket.create_connection(("127.0.0.1", port), timeout=3) as c:
                c.sendall(raw)
                return c.recv(4096)
        self.assertIn(b" 403 ", ask(b"GET /d/ok?k=wrong HTTP/1.1\r\nHost: x\r\n\r\n"))
        self.assertNotIn(b"Python", ask(b"GET /d/ok?k=wrong HTTP/1.1\r\nHost: x\r\n\r\n"))
        self.assertIn(b" 414 ", ask(b"GET /d/ok?k=" + b"a" * 2000 + b" HTTP/1.1\r\n\r\n"))

    def test_log_has_no_query_place_or_token(self):
        # ADR-0010 2.9: a log line is the method, the path and the status. Made-up place and token.
        import socket
        srv = relay.make_server(self.make([self.plain("ok", "/ok")]), 0)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close); self.addCleanup(srv.shutdown)
        port = srv.server_address[1]
        place = "lat=10.123456&lon=20.654321&latitude=10.123456&longitude=20.654321"
        secret = "k=t0k3n-test&token=t0k3n-test&"
        def ask(raw):
            with socket.create_connection(("127.0.0.1", port), timeout=3) as c:
                c.sendall(raw)
                return c.recv(4096)
        err = io.StringIO()
        with mock.patch("sys.stderr", err):
            for q in (secret + place, "k=wrong&" + place, place):   # answered, refused (403), no token
                ask(("GET /d/ok?%s HTTP/1.1\r\nHost: x\r\n\r\n" % q).encode())
                ask(("GET /t?%s&v=1&view=map HTTP/1.1\r\nHost: x\r\n\r\n" % q).encode())
                ask(("GET /nothing-here?%s HTTP/1.1\r\nHost: x\r\n\r\n" % q).encode())
            ask(b"GET /d/ok?" + (secret + place).encode() + b"&x=" + b"a" * 1500 + b" HTTP/1.1\r\n\r\n")   # 414
            ask(b"BAD " + (secret + place).encode() + b"\r\n\r\n")                                   # not a request line
        log = err.getvalue()
        self.assertRegex(log, r"relay: GET /d/ok \d{3}\n")
        self.assertIn("relay: GET /d/ok 403\n", log)
        self.assertIn("relay: None  400\n", log)   # the request line itself is not in the log
        self.assertGreaterEqual(len(log.splitlines()), 10)
        for bad in ("t0k3n", "k=", "token", "lat", "lon", "10.123", "20.654", "123456", "654321", "?", "&", "BAD", "Bad", "URI"):
            self.assertNotIn(bad, log)

    def test_outside_clients_get_no_answer_and_no_log(self):
        class Peer:   # a public address: nothing is read, nothing sent, nothing logged
            sent = b""
            def settimeout(self, t): pass
            def makefile(self, *a, **kw): return self
            def readline(self, *a): raise AssertionError("read from a public client")
            def read(self, *a): raise AssertionError("read from a public client")
            def write(self, b): self.sent += b
            def flush(self): pass
            def closed(self): return False
            def sendall(self, b): self.sent += b
            def close(self): pass
        srv = relay.make_server(self.make([self.plain("ok", "/ok")]), 0)
        self.addCleanup(srv.server_close)
        err, c = io.StringIO(), Peer()
        with mock.patch("sys.stderr", err):
            srv.RequestHandlerClass(c, ("8.8.8.8", 1), srv)
        self.assertEqual((c.sent, err.getvalue()), (b"", ""))

    def test_server_drops_a_silent_client(self):
        class Silent:   # a connection whose first read times out: what the handler's socket timeout does
            timeout, sent = None, b""
            def settimeout(self, t): self.timeout = t
            def makefile(self, *a, **kw): return self
            def readline(self, *a): raise TimeoutError("timed out")
            def sendall(self, b): self.sent += b
            def close(self): pass
        srv = relay.make_server(self.make([self.plain("ok", "/ok")]), 0)
        self.addCleanup(srv.server_close)
        c = Silent()
        with mock.patch("sys.stderr", io.StringIO()):
            srv.RequestHandlerClass(c, ("127.0.0.1", 1), srv)   # returns, its log line written: the thread is not held
        self.assertEqual((c.timeout, c.sent), (10, b""))       # 10 s on the socket; nothing answered

    def test_ok_then_401_keeps_last_answer_and_reason(self):
        r = self.make([self.plain("ok", "/ok")])
        self.assertEqual(self.get(r, "/d/ok"), (503, "text/plain", "e=cold\n"))
        self.assertIsNone(r.refresh("ok"))
        code, _, body = self.get(r, "/d/ok")
        self.assertEqual(code, 200)
        self.assertEqual(body, "l=TEST\nt=42.4\nc=+25%\nd=00ff80\na=0\n")
        r.adapters["ok"]["url"] = self.base + "/401"
        self.now[0] += 120
        err = r.refresh("ok")
        self.assertEqual(err, 'http 401 {"error":"invalid api key"}')   # the upstream's reason is kept
        self.assertEqual(self.get(r, "/d/ok")[2].splitlines()[-1], "a=120")   # old answer, older

    def test_401_slow_bad_json_without_answer(self):
        r = self.make([self.plain("u", "/401"), self.plain("s", "/slow", timeout=0.3), self.plain("b", "/bad"), self.plain("x", "/cut")])
        real, asked = urllib.request.urlopen, []
        def urlopen(req, timeout=None):   # /slow: the read times out after the adapter's timeout, as a socket's would
            if "/slow" not in req.full_url: return real(req, timeout=timeout)
            asked.append(timeout); raise TimeoutError("timed out")
        with mock.patch.object(relay.urllib.request, "urlopen", urlopen):
            for n, why in (("u", "http 401"), ("s", "timeout"), ("b", "json"), ("x", "net")):
                self.assertTrue(r.refresh(n).startswith(why), n)
                self.assertEqual(self.get(r, "/d/" + n), (503, "text/plain", "e=%s\n" % r.cache[n]["err"]))
        self.assertEqual(asked, [0.3])

    def test_per_adapter_limit(self):
        r = self.make([self.plain("ok", "/ok", limit=3)])
        r.refresh("ok")
        self.assertEqual([self.get(r, "/d/ok")[0] for _ in range(4)], [200, 200, 200, 429])
        self.now[0] += 61
        self.assertEqual(self.get(r, "/d/ok")[0], 200)

    def test_unknown_adapter(self):
        self.assertEqual(self.get(self.make([]), "/d/nope")[0], 404)

    # --- plugins (RELAY_PLUGINS) ---
    def plugged(self, adapters, code):
        r0 = self.make([])   # a temp relay dir to put the plugin directory in
        os.mkdir(os.path.join(r0.root, "plug"))
        open(os.path.join(r0.root, "plug", "mine.py"), "w").write(code)
        for a in adapters:
            json.dump(a, open(os.path.join(r0.root, "adapters", a["name"] + ".json"), "w"))
        return relay.Relay(r0.root, {**r0.env, "RELAY_PLUGINS": "plug"}, clock=lambda: self.now[0])

    def test_plugin_feeds_a_plain_adapter(self):
        r = self.plugged([{"name": "p", "plugin": "mine", "out": {"l": "P", "t": {"path": "$.v", "dec": 0}}}],
                         "def source(adapter, env, place=None):\n    return {'v': 7}\n")
        self.assertIsNone(r.refresh("p"))
        self.assertIn("t=7", self.get(r, "/d/p")[2])

    def test_plugin_crash_is_a_reason_and_missing_plugin_refused(self):
        r = self.plugged([{"name": "p", "plugin": "mine", "out": {"l": "P"}}], "def source(adapter, env, place=None):\n    1 / 0\n")
        self.assertEqual(r.refresh("p"), "plugin mine: ZeroDivisionError")
        with self.assertRaises(SystemExit):
            self.plugged([{"name": "q", "plugin": "other", "out": {}}], "def source(a, e, p=None):\n    return {}\n")


if __name__ == "__main__":
    unittest.main()
