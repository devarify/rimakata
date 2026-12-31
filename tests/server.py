"""Pretend LRCLIB over HTTPS, under /cadangan the second source, and under /rilis and /rilis2 the two places of a release.
server.py cert.pem key.pem port_file
What they are asked goes into utama.txt and cadangan.txt beside the port file; jawab.txt there changes what is answered for the title Ragu,
terjemah.txt how translations are answered, and what is to be translated goes into kirim.txt, the moment in ms into kapan.txt;
with pelan.txt every answer but the one for Baru takes that many seconds, with mogok.txt nothing works, with macet.txt not for the title in it, and sibuk.txt sends the next one away once."""
import http.server, json, os, ssl, sys, time, urllib.parse
BESIDE = os.path.dirname(os.path.abspath(sys.argv[3]))
S = "[00:01.00]satu\n[00:02.00]dua"
W = "[Chorus]\nkata pertama\nkata kedua\n\nkata ketiga\nkata keempat"
def beside(name):
    try: return open(f"{BESIDE}/{name}").read().strip()
    except OSError: return ""
# How the title Ragu is answered, by what jawab.txt says: the first source and the second one.
PLAIN = "\n\n".join("\n".join(f"Bait {i} baris {k}, kata demi kata" for k in range(1, 5)) for i in range(1, 9))
def rec(**k):
    r = dict(trackName="x", artistName="Band", albumName="Album", duration=210.4, plainLyrics="p", syncedLyrics=S); r.update(k); return r
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def date_time_string(self, *a): return beside("jam.txt") or super().date_time_string(*a) # what goes out as Date
    def reply(self, code, body, cut=0):
        self.send_response(code); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body[:len(body) - cut])
    def do_GET(self):
        u = urllib.parse.urlparse(self.path); q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}; t = q.get("track_name", "")
        assert self.headers["User-Agent"].startswith("Rimakata/")
        if u.path.startswith("/cadangan/"): return self.second(u.path, t, q)
        if u.path.startswith("/terjemah/"): return self.translate(u.path, q)
        if u.path.startswith(("/rilis/", "/rilis2/")): return self.release(*u.path[1:].split("/", 1))
        with open(f"{BESIDE}/utama.txt", "a") as f: f.write(f"{u.path} {t}\n")
        if t != "Baru": time.sleep(float(beside("pelan.txt") or 0))
        if t == "Sibuk":
            self.send_response(429); self.send_header("Retry-After", beside("tunggu.txt") or "2"); self.send_header("Content-Length", "2"); self.end_headers(); return self.wfile.write(b"{}")
        if beside("mogok.txt") or (t and beside("macet.txt") == t): return self.reply(500, b"{}")
        if beside("sibuk.txt"): # once
            wait = beside("sibuk.txt"); os.unlink(f"{BESIDE}/sibuk.txt"); self.send_response(429); self.send_header("Retry-After", wait); self.send_header("Content-Length", "2"); self.end_headers(); return self.wfile.write(b"{}")
        if t.startswith("Massal "): # a lot of songs: every fifth isn't there, and every seventh only has words
            n = int(t.split()[1]); r = [] if n % 5 == 4 else [rec(trackName=t, syncedLyrics=None, plainLyrics=W)] if n % 7 == 6 else [rec(trackName=t)]
            return self.reply(200 if r or "/search" in u.path else 404, json.dumps(r if "/search" in u.path else r[0] if r else {}).encode())
        if t == "Ragu" and beside("jawab.txt"):
            how = beside("jawab.txt"); r = [rec(trackName=t, plainLyrics=PLAIN, syncedLyrics=None)] if "polos" in how else [rec(trackName=t, plainLyrics=None, syncedLyrics=None, instrumental=True)] if "instrumental" in how else []
            return self.reply(200 if r or "/search" in u.path else 404, json.dumps(r if "/search" in u.path else r[0] if r else {}).encode())
        if u.path == "/api/get" and not 1 <= float(q["duration"]) <= 3600: return self.reply(400, b'{"message":"duration: must be between 1 and 3600"}') # as LRCLIB does
        if t == "Lambat": time.sleep(12)
        if t == "Banyak": return self.reply(200, b"[" + b"1," * 400000 + b"1]")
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
        # Only words: those of the same recording come first, then the one that is nearest in length.
        if t == "Kata": r = [rec(trackName=t, duration=150, syncedLyrics=S, plainLyrics="jauh\nsekali\nbedanya\nini"), rec(trackName=t, duration=228, plainLyrics="lebih dekat\ntetapi\nbeda rekaman"), rec(trackName=t, syncedLyrics=None, plainLyrics=W), rec(trackName="Kata (Live)", plainLyrics="bukan\nini\njuga")]
        if t == "Versi Lain": r = [rec(trackName=t, duration=240, plainLyrics="versi yang\nlebih\npanjang"), rec(trackName=t, duration=215, plainLyrics="versi yang\npaling\ndekat"), rec(trackName=t, duration=400, plainLyrics="terlalu\njauh\nbedanya")]
        if t == "Terlalu Lain": r = [rec(trackName=t, duration=400, plainLyrics="terlalu\njauh\nbedanya"), rec(trackName=t, artistName="Lain", plainLyrics="orang\nlain\nini")]
        if t == "Sunyi": r = [rec(trackName=t, instrumental=True, syncedLyrics=None, plainLyrics=None), rec(trackName=t, duration=260, plainLyrics="kata dari\nversi\nlain")]
        if t == "Hampir Sunyi": r = [rec(trackName=t, instrumental=True, syncedLyrics="", plainLyrics=""), rec(trackName=t, albumName="Lain", syncedLyrics=None, plainLyrics=W)]
        if t == "Sangat Panjang": r = [rec(trackName=t, duration=5000)]
        if t == "Hampa": r = [rec(trackName=t, syncedLyrics="[00:01.00]\n[00:02.00] \n[00:03.00]", plainLyrics=W)]
        if t == "Raksasa": r = [rec(trackName=t, syncedLyrics=None, plainLyrics="kata yang sama\n" * 9000), rec(trackName=t, syncedLyrics="[00:01.00]kata yang sama\n" * 9000)]
        if t == "Nol": r = [rec(trackName=t, syncedLyrics="[00:00.00]kata a\n[00:00.00]kata b\n[00:00.00]kata c", plainLyrics=W)]
        if t == "Dua3 Empat": r = [rec(trackName="Dua 3 Empat", artistName="B and")]
        if t == "Ragu": r = [rec(trackName="Ragu", duration=214), rec(trackName="Ragu 2"), rec(trackName="Ragu", syncedLyrics="tanpa waktu")]
        if t == "Baru": r = [rec(trackName="Baru")]
        self.reply(200, json.dumps(r).encode())
    # As MyMemory answers, tried on 31 December 2026. How it says that the day's share is used up is only known from what others tell:
    # github.com/GilgameshCaw/Caw/pull/753 (December 2026), github.com/terryyin/translate-python/issues/84
    def translate(self, path, q):
        said, pair, how = q.get("q", ""), q.get("langpair", ""), beside("terjemah.txt")
        with open(f"{BESIDE}/kirim.txt", "a") as f: f.write(json.dumps([path, pair, len(said.encode()), said, sorted(q)], ensure_ascii=False) + "\n")
        with open(f"{BESIDE}/kapan.txt", "a") as f: f.write(f"{time.monotonic() * 1000:.0f}\n")
        time.sleep(float(beside("pelan.txt") or 0))
        def tell(text, state=200, code=200, full=False, **more): self.reply(code, json.dumps(dict(responseData=dict(translatedText=text, match=0.85), quotaFinished=full, responseDetails="", responseStatus=state, matches=[], **more)).encode())
        warning = "MYMEMORY WARNING: YOU USED ALL AVAILABLE FREE TRANSLATIONS FOR TODAY. NEXT AVAILABLE IN  " + ("00 HOURS 00 MINUTES 03" if how == "habis-sebentar" else "09 HOURS 12 MINUTES 05") + " SECONDS VISIT HTTPS://MYMEMORY.TRANSLATED.NET/DOC/USAGELIMITS.PHP TO TRANSLATE MORE"
        if len(said) > 500: return tell("QUERY LENGTH LIMIT EXCEEDED. MAX ALLOWED QUERY : 500 CHARS", "403")
        if how in ("habis", "habis-sebentar"): return tell(warning, 429, 429)
        if how == "habis-rinci": return self.reply(429, json.dumps(dict(responseData=dict(translatedText=""), quotaFinished=None, responseDetails=warning, responseStatus=429)).encode())
        if how == "habis-200": return tell(warning, 200, 200, True)
        if how == "habis-kata": return tell(warning, "200")
        if how == "sama" or (how == "sama-sebagian" and said.startswith("baleni")): return tell("PLEASE SELECT TWO DISTINCT LANGUAGES", "403")
        if how == "tolak": return tell("INVALID LANGUAGE PAIR SPECIFIED. EXAMPLE: LANGPAIR=EN|IT USING 2 LETTER ISO OR RFC3066 LIKE ZH-CN. ALMOST ALL LANGUAGES SUPPORTED BUT SOME MAY HAVE NO CONTENT", "403")
        if how == "mogok": return self.reply(500, b"{}")
        if how == "padat": return self.reply(429, b"too many requests")
        if how == "hotel": return self.reply(200, b"<html>login hotel</html>")
        if how == "hampa": return self.reply(200, b'{"responseData":null,"responseStatus":200}')
        if how == "angka": return self.reply(200, b'{"responseData":{"translatedText":7},"responseStatus":200}')
        if how == "arti": # what it really answered on 31 December 2026, for the pictures in docs/
            means = {"The lamp is on the hill": "Lentera ada di bukit", "And you are on your way": "Dan kau sedang dalam perjalanan", "Stay with me": "Tetaplah bersamaku", "The road is long and the night is cold": "Jalannya panjang dan malamnya dingin", "I'll wait for the rain": "Aku akan menunggu hujan"}
            return tell("\n".join(means.get(r, r) for r in said.split("\n")))
        rows = [r if r == "Stay with me" else "Arti: " + r for r in said.split("\n")]
        if how == "kurang": rows = rows[:-1]
        if how == "aneh": rows = ["Don&#39;t &quot;go&quot; &amp;lt;\x07x", "p" * 900, "", *rows[3:]]
        tell("\n".join(rows))
    def second(self, path, t, q):
        with open(f"{BESIDE}/cadangan.txt", "a") as f: f.write(f"{path} {q.get('artist_name')}|{t}|{q.get('album_name')}|{q.get('duration')}\n")
        time.sleep(float(beside("pelan.txt") or 0))
        if path != "/cadangan/api/get": return self.reply(404, b"{}")
        if t.startswith("Massal ") and beside("lengkap.txt"): return self.reply(200, json.dumps(rec(trackName=t)).encode())
        if t in ("Lima", "Rusak"): return self.reply(200, json.dumps(rec(trackName=t, syncedLyrics="[00:01.00]dari\n[00:02.00]cadangan")).encode())
        if t == "Hanya Cadangan" or (t == "Ragu" and "cadangan" in beside("jawab.txt")): return self.reply(200, json.dumps(rec(trackName=t, syncedLyrics="[00:01.00]dari\n[00:02.00]cadangan\n[00:03.00]c", plainLyrics=W)).encode())
        if t == "Kepanjangan": return self.reply(200, json.dumps(rec(trackName=t, syncedLyrics="[00:01.00]a\n[03:40.00]lewat akhir", plainLyrics=W)).encode())
        if t == "Salah Lagu": return self.reply(200, json.dumps(rec(trackName="Lagu Lain", syncedLyrics=S)).encode())
        if t == "Ditolak": self.send_response(429); self.send_header("Retry-After", "3600"); self.send_header("Content-Length", "2"); self.end_headers(); return self.wfile.write(b"{}")
        self.reply(404, b'{"title":"Not Found"}')
    def release(self, place, path):
        """The folder dist beside the port file: /rilis as whole files, /rilis2 in pieces. ulah.txt says who misbehaves, and how."""
        name = path.split("/")[-1]; how = beside("ulah.txt").split()
        with open(f"{BESIDE}/rilis.txt", "a") as f: f.write(f"{place} {name}\n")
        with open(f"{BESIDE}/rilis-agen.txt", "a") as f: f.write(self.headers["User-Agent"] + "\n")
        if f"mati:{place}" in how: return self.reply(503, b"sibuk")
        if f"rusak:{name}" in how: return self.reply(500, b"rusak")
        try: data = open(f"{BESIDE}/dist/{path}", "rb").read()
        except OSError: return self.reply(404, b"404: Not Found")
        if f"putus:{name}" in how: self.close_connection = True; return self.reply(200, data, len(data) // 2)
        pieces = place == "rilis2"; self.send_response(200); self.send_header(*(("Transfer-Encoding", "chunked") if pieces else ("Content-Length", str(len(data))))); self.end_headers()
        size = 512 if f"butir:{name}" in how else min(65536, len(data) // 4 + 1) if f"macet:{name}" in how else 65536
        for i in range(0, len(data), size):
            c = data[i:i + size]; self.wfile.write(b"%x\r\n%s\r\n" % (len(c), c) if pieces else c)
            if f"pelan:{name}" in how: time.sleep(0.1)
            if f"macet:{name}" in how and i > len(data) // 3: time.sleep(5)
        if pieces: self.wfile.write(b"0\r\n\r\n")
class Quiet(http.server.ThreadingHTTPServer):
    def handle_error(self, *a): pass  # the app hangs up when a newer song is asked for
s = Quiet(("127.0.0.1", 0), H); s.daemon_threads = True
c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(sys.argv[1], sys.argv[2]); s.socket = c.wrap_socket(s.socket, server_side=True)
open(sys.argv[3], "w").write(str(s.server_address[1])); s.serve_forever()
