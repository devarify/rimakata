"""Pretend songs and real cover pictures for the simulator. make_music.py folder"""
import math, os, struct, sys, zlib
root = sys.argv[1]
def png(path, w, h, f):
    raw = b"".join(b"\0" + bytes(c for x in range(w) for c in f(x / w, y / h)) for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
def rain(x, y):
    if math.hypot(x - .66, y - .34) < .17: return (255, 221, 176)
    return (255, 134, 165) if ((x * .98 + y * .2) * 300) % 17 < 3 else (126, 29, 68)
def sea(x, y):
    r = math.hypot(x - .5, y - 1.16) * 300
    return (111, 227, 196) if r % 25 < 8 else (19, 97, 91)
def noon(x, y):
    if math.hypot(x - .5, y - .74) < .2: return (255, 243, 207)
    return (244, 196, 48) if math.atan2(y - .74, x - .5) * 12 / math.pi % 1.6 < 1.1 else (217, 72, 28)
os.makedirs(root, exist_ok=True)
covers = {"Kota Selepas Hujan": rain, "Garis Pantai": sea, "Musim Kemarau": noon}
genres = {"Senja Utara": "Pop", "Ruang Teduh": "Ambient", "Kawan Lama": "Pop", "Band": "Rock"}
years = {"Kota Selepas Hujan": "2019", "Garis Pantai": "2023-04-01", "Musim Kemarau": "2008"}
def song(folder, n, title, artist, album, ms, extra=""):
    d = f"{root}/{folder}"; os.makedirs(d, exist_ok=True); c = f"{root}/.{album}.png"
    if album in covers and not os.path.exists(c): png(c, 300, 260 if album == "Garis Pantai" else 300, covers[album])
    row = lambda s: struct.pack("<I", len(s.encode())) + s.encode()
    tags = row("uji") + struct.pack("<I", 6) + b"".join(row(s) for s in (f"TITLE={title}", f"ARTIST={artist}", f"ALBUM={album}", f"TRACKNUMBER={n}", f"GENRE={genres.get(artist, '')}", f"DATE={years.get(album, '')}"))
    blocks = [(0, bytes(10) + (48000 << 44 | 1 << 41 | 15 << 36 | ms * 48).to_bytes(8, "big") + bytes(16)), (4, tags)]
    if album in covers:
        p = open(c, "rb").read(); blocks.append((6, struct.pack(">II", 3, 9) + b"image/png" + bytes(20) + struct.pack(">I", len(p)) + p))
    head = b"".join(bytes([t | (128 if i == len(blocks) - 1 else 0)]) + len(b).to_bytes(3, "big") + b for i, (t, b) in enumerate(blocks))
    open(f"{d}/{n:02d} {title or 'tanpa'}.flac", "wb").write(b"fLaC" + head + f"FAKE\nms={ms}\n{extra}".encode())
def lrc(folder, name, rows): open(f"{root}/{folder}/{name}.lrc", "w", encoding="utf-8").write("\n".join("[%02d:%05.2f]%s" % (t // 60, t % 60, x) for t, x in rows))
a = ("Senja Utara", "Kota Selepas Hujan")
song("Senja", 1, "Lampu Jalan", *a, 228000); song("Senja", 2, "Lantai Dua", *a, 201000); song("Senja", 3, "Kereta Terakhir", *a, 243000)
lrc("Senja", "01 Lampu Jalan", [(2, "Hujan reda di ujung kota"), (3.5, "Lampu jalan belum tidur"), (5, "Kau titipkan separuh cerita"), (42, "Di kursi yang masih basah"), (58, "Pulanglah pelan-pelan"), (68, "Malam ini milik kita"), (79, "Biar jalan yang menghafal"), (90, "Langkah kaki kita berdua yang tak pernah benar-benar sampai ke rumah"), (100, ""), (118, "Toko tutup satu per satu dan kau masih ingin bernyanyi sampai suaramu habis dan pagi datang lagi ke kota kita yang basah"), (150, "夜の街に雨が降る"), (166, "Pulanglah pelan-pelan")])
b = ("Ruang Teduh", "Garis Pantai")
song("Teduh", 1, "Pasang", *b, 254000); song("Teduh", 2, "Karang", *b, 1500); song("Teduh", 3, "Mercusuar", *b, 268000)
c = ("Kawan Lama", "Musim Kemarau")
song("Kawan", 1, "Tengah Hari", *c, 196000); song("Kawan", 2, "Debu", *c, 187000)
song("Band", 1, "Baru", "Band", "Album", 210000); song("Band", 2, "Ragu", "Band", "Album", 210000); song("Band", 3, "Lima", "Band", "Album", 210000)
song("Lain", 1, "周杰伦的一首歌曲名字", "周杰伦", "叶惠美", 200000)
song("Lain", 2, "Judul Yang Sangat Panjang Sekali Sampai Tidak Muat Di Layar Bulat", "Nama Artis Yang Juga Sangat Panjang Untuk Layar Ini", "叶惠美", 5000000)
os.makedirs(f"{root}/Zrusak", exist_ok=True); open(f"{root}/Zrusak/rusak.mp3", "w").write("bukan lagu")
open(f"{root}/catatan.lrc", "w").write("beli kabel, kartu TF, baterai")
lrc("Kawan", "cadangan", [(1, "Matahari tepat di atas kepala"), (3, "Bayangan kita jadi kecil")])
for i in range(30): song("Kumpulan", i + 1, f"{'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123'[i]}wan {i + 1}", "Paduan Suara", "Kumpulan Awan", 90000)
open(f"{root}/Sore.m3u", "w").write("#EXTM3U\nTeduh/01 Pasang.flac\nKawan\\01 Tengah Hari.flac\ntidak ada.flac\n")
