"""Pretend LRCLIB over HTTPS. server.py cert.pem key.pem port_file"""
import http.server, json, ssl, sys, time, urllib.parse
S = "[00:01.00]satu\n[00:02.00]dua"
def rec(**k):
    r = dict(trackName="x", artistName="Band", albumName="Album", duration=210.4, plainLyrics="p", syncedLyrics=S); r.update(k); return r
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def reply(self, code, body, cut=0):
        self.send_response(code); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body[:len(body) - cut])
    def do_GET(self):
        u = urllib.parse.urlparse(self.path); q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}; t = q.get("track_name", "")
        assert self.headers["User-Agent"].startswith("Rimakata/")
        if t == "Lambat": time.sleep(12)
        if t == "Rusak": return self.reply(200, b"<html>login hotel</html>")
        if t == "Lima": return self.reply(500, b"{}")
        if t == "Kosong": return self.reply(200, b"")
        if t == "Aneh": return self.reply(200, b"[1,null,{\"a\":")
        if t == "Putus": self.close_connection = True; return self.reply(200, json.dumps(rec(trackName=t)).encode(), 30)
        if t == "Potong":
            b = json.dumps(rec(trackName=t)).encode(); self.send_response(200); self.send_header("Transfer-Encoding", "chunked"); self.end_headers()
            for i in range(0, len(b), 50): c = b[i:i + 50]; self.wfile.write(b"%x\r\n%s\r\n" % (len(c), c))
            return self.wfile.write(b"0\r\n\r\n")
        if u.path == "/api/get":
            if t in ("Baru", "Lanjut", "Punya"): return self.reply(200, json.dumps(rec(trackName=t)).encode())
            if t == "Polos": return self.reply(200, json.dumps(rec(trackName=t, syncedLyrics=None)).encode())
            return self.reply(404, b'{"code":404}')
        r = []
        if t == "Cari": r = [rec(trackName="Cari (Live)"), rec(trackName="Cari", duration=230), rec(trackName="Cari", artistName="Lain"), None, 5, {}, rec(trackName="Cari", duration="210"), rec(trackName="Cari", albumName="Beda"), rec(trackName="CARI", syncedLyrics="[00:01.00]tepat\n[00:02.00]b\n[00:03.00]c")]
        if t == "Ragu": r = [rec(trackName="Ragu", duration=214), rec(trackName="Ragu 2"), rec(trackName="Ragu", syncedLyrics="tanpa waktu")]
        if t == "Baru": r = [rec(trackName="Baru")]
        self.reply(200, json.dumps(r).encode())
class Quiet(http.server.ThreadingHTTPServer):
    def handle_error(self, *a): pass  # the app hangs up when a newer song is asked for
s = Quiet(("127.0.0.1", 0), H); s.daemon_threads = True
c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(sys.argv[1], sys.argv[2]); s.socket = c.wrap_socket(s.socket, server_side=True)
open(sys.argv[3], "w").write(str(s.server_address[1])); s.serve_forever()
