#!/usr/bin/env python3
"""Mata dan jari untuk program rilis yang asli: program.py <folder gambar> <versi> <perintah...>

Dijalankan oleh program.sh di dalam sistem file buatan. Yang diperiksa hanya yang tidak terlihat oleh sim.c dan test_main.c: berkasnya
sendiri, persis seperti yang disalin ke kartu. Gambarnya sampai ke layar, jari dan tombolnya sampai ke program, lagunya berbunyi, dan
ia berakhir dengan sopan."""
import os, signal, struct, subprocess, sys, time, zlib

out, version, command = sys.argv[1], sys.argv[2], sys.argv[3:]
app = os.path.dirname(os.environ["PROGRAM"])
finger, keys = (os.open(os.environ[n], os.O_RDWR) for n in ("JARI", "TOMBOL"))
good = bad = 0


def check(x, what):
    global good, bad
    if x:
        good += 1
    else:
        bad += 1
        print("GAGAL", what)


def trace():
    try:
        return open(app + "/jejak.txt", encoding="utf-8", errors="replace").read()
    except OSError:
        return ""


def device():
    """Where the picture lies, light, frames heard, attenuation, power of the DAC, underruns, frames nobody heard."""
    for _ in range(20):
        try:
            row = open(os.environ["KEADAAN"]).read().split()
            if len(row) == 7:
                return [int(v) for v in row]
        except OSError:
            pass
        time.sleep(0.05)
    return [0] * 7


def picture():
    at = device()[0] * 1440
    with open(os.environ["LAYAR"], "rb") as f:
        f.seek(at)
        return f.read(360 * 1440)


def until(done, seconds, step=0.05):
    end = time.time() + seconds
    while time.time() < end:
        if done():
            return True
        time.sleep(step)
    return bool(done())


def still(seconds=5):
    """Waits until nothing moves any more."""
    last, since, end = picture(), time.time(), time.time() + seconds
    while time.time() < end and time.time() - since < 0.3:
        time.sleep(0.07)
        now = picture()
        if now != last:
            last, since = now, time.time()
    return last


def keep(name):
    raw, rows = picture(), bytearray()
    for y in range(359, -1, -1):  # the panel is mounted upside down
        rows += b"\0"
        for x in range(359, -1, -1):
            b, g, r = raw[y * 1440 + x * 4:y * 1440 + x * 4 + 3]
            rows += bytes((r, g, b))
    part = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    with open(f"{out}/{name}.png", "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", 360, 360, 8, 2, 0, 0, 0)) + part(b"IDAT", zlib.compress(bytes(rows), 6)) + part(b"IEND", b""))
    colors = len({raw[i:i + 3] for i in range(0, len(raw), 404)})
    check(colors > 20, f"{name}: hampir kosong, {colors} warna")


def event(kind, code, value):
    t = time.time()
    return struct.pack("<iiHHi", int(t), int(t % 1 * 1e6), kind, code, value)


def touch(x, y):
    os.write(finger, event(3, 57, 1) + event(3, 53, 359 - x) + event(3, 54, 359 - y) + event(1, 330, 1) + event(0, 0, 0))


def lift():
    os.write(finger, event(3, 57, -1) + event(1, 330, 0) + event(0, 0, 0))


def tap(x, y):
    before = still()
    touch(x, y)
    time.sleep(0.09)
    lift()
    check(until(lambda: picture() != before, 5), f"ketukan di {x},{y} tidak mengubah apa pun")
    still()


def drag(x0, y0, x1, y1):
    for i in range(9):
        touch(x0 + (x1 - x0) * i // 8, y0 + (y1 - y0) * i // 8)
        time.sleep(0.02)
    lift()
    time.sleep(0.2)
    still()


def key(code):
    os.write(keys, f"{code} 1 ".encode())
    time.sleep(0.12)
    os.write(keys, f"{code} 0 ".encode())
    time.sleep(0.3)


def plays(seconds=0.8):
    before = device()[2]
    time.sleep(seconds)
    return device()[2] - before > 44100 * seconds / 3


def begin(*more):
    said = open("/tmp/keluar.txt", "ab")
    p = subprocess.Popen(command + list(more), stdout=said, stderr=said, stdin=subprocess.DEVNULL)
    check(until(lambda: p.poll() is not None or "opened: logo" in trace(), 25) and p.poll() is None, "tidak terbuka")
    check(until(lambda: p.poll() is not None or "songs found" in trace(), 20) and p.poll() is None, "kartunya tidak terbaca")
    still()
    return p


def end(p, name):
    p.send_signal(signal.SIGTERM)
    check(until(lambda: p.poll() is not None, 10), f"{name}: tidak berakhir")
    if p.poll() is None:
        p.kill()
        p.wait()
    t = trace()
    check(p.returncode == 0, f"{name}: keluar dengan {p.returncode}")
    check(t.rstrip().endswith("closed"), f"{name}: jejaknya tidak ditutup")
    check(f"Rimakata {version}" in t, f"{name}: bukan versi {version}")
    for sign in ("crash", "trouble", "ran dry", "no decoder"):
        check(sign not in t, f"{name}: '{sign}' di jejaknya")


def shown():
    """The page of the last row that names one."""
    n = [int(r.rsplit("page ", 1)[1]) for r in trace().splitlines() if r.rsplit(" ", 1)[0].endswith("page")]
    return n[-1] if n else None


def on(page, name):
    check(until(lambda: shown() == page, 4), f"{name}: halaman {shown()}, bukan {page}")
    keep(name)


try:
    # Somebody opens it for the very first time.
    p = begin()
    keep("asli-1-pertama")
    end(p, "pertama kali")
    check(device()[0] == 360, "gambar pemutar bawaan tidak dikembalikan")

    # The second time: all songs, and one of them plays.
    p = begin()
    keep("asli-2-beranda")
    tap(250, 240)
    on(6, "asli-3-semua-lagu")
    tap(180, 180)
    check(until(lambda: device()[4] == 1, 5) and plays(), "lagunya tidak berbunyi")
    on(7, "asli-4-memutar")

    # Louder, dark, light again but locked, and a stroke opens it: the music plays through all of that. Then paused, and on again.
    loud = device()[3]
    key(252)
    check(until(lambda: device()[3] != loud, 3), "tombol volume")
    key(259)
    check(until(lambda: device()[1] == 0, 3) and plays(), "tombol daya memadamkan layar, dan lagunya jalan terus")
    key(265)
    check(until(lambda: device()[1] > 0, 3), "tombol daya menyalakan layar")
    still()
    drag(180, 320, 180, 120)
    key(250)
    check(until(lambda: not plays(0.3), 3), "tombol putar menjeda")
    key(250)
    check(until(lambda: plays(0.5), 4), "tombol putar melanjutkan")

    # Home, the search, and three letters.
    for _ in range(3):
        if shown() != 0:
            tap(180, 25)
            time.sleep(2)
    on(0, "asli-5-pulang")
    tap(122, 43)
    keep("asli-6-cari")
    for x in (39, 70, 101):
        tap(x, 112)
    keep("asli-7-mengetik")
    end(p, "kedua kali")
    d = device()
    check(d[4] == 0 and d[6] == 0, f"DAC-nya masih menyala, atau {d[6]} bingkai tidak terdengar")

    # As the version before opens it after an update: the song goes on.
    p = begin("lanjut", "360", "0/0")
    check("started by the version before" in trace(), "tidak mengenali versi yang membukanya")
    check(until(lambda: device()[4] == 1, 5) and plays(), "lagunya tidak dilanjutkan")
    keep("asli-8-sesudah-pembaruan")
    end(p, "sesudah pembaruan")
finally:
    if bad:
        print("--- jejak\n" + trace()[-3000:])
        print("--- keluaran\n" + open("/tmp/keluar.txt", errors="replace").read()[-1500:])
print(f"program rilis {version}: {good} lulus, {bad} gagal")
sys.exit(bad != 0)
