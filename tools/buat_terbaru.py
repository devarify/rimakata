"""Buat dist/terbaru, daftar isi rilis yang dibaca Rimakata saat mencari pembaruan.
buat_terbaru.py <versi> <kunci pribadi> <kunci umum> <folder dist> [ringkasan fitur, biasanya assets/yang-baru.txt]

Baris pertama nama dan versi, lalu SHA-256, ukuran, dan nama tiap file di apps/rimakata. Sesudahnya, di belakang "#+", apa yang
baru di versi ini, dan di versi sebelumnya selama masih muat: itu yang dibaca orang sebelum menekan Perbarui. Versi sebelum
1.12.0 melewati baris yang dimulai dengan "#". Baris terakhir tanda tangan ECDSA P-256 atas semua baris di atasnya.
Rimakata hanya memasang file yang cocok dengan daftar yang tanda tangannya sah.
Tanda tangan baru hanya dibuat bila daftarnya berubah, jadi membangun ulang versi yang sama memberi file yang sama."""
import base64, hashlib, pathlib, re, subprocess, sys, tempfile
version, private, public, dist = sys.argv[1], pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3]), pathlib.Path(sys.argv[4])
told = pathlib.Path(sys.argv[5]) if len(sys.argv) > 5 else pathlib.Path(__file__).resolve().parent.parent / "assets" / "yang-baru.txt"
MARK, NUMBER = "tanda ", r"\d{1,3}\.\d{1,3}\.\d{1,3}"
MOST = 3900 # semua versi sejak 1.6.0 membaca daftar sampai 4096 byte; tanda tangannya sekitar 100
def genuine(text, signature):
    with tempfile.NamedTemporaryFile() as f:
        f.write(signature); f.flush()
        return subprocess.run(["openssl", "dgst", "-sha256", "-verify", str(public), "-signature", f.name], input=text.encode("utf-8"), capture_output=True).returncode == 0
def number(v): return tuple(int(n) for n in v.split("."))
def news(): # one piece for each version up to this one, the newest first
    pieces = []
    for row in told.read_text("utf-8").splitlines() if told.exists() else []:
        row = row.strip()
        if not row or row.startswith("#"): continue
        if re.fullmatch(NUMBER, row): pieces.append((row, []))
        if pieces: pieces[-1][1].append(f"#+{row}\n")
    return [(v, "".join(rows)) for v, rows in pieces if number(v) <= number(version)]
if not re.fullmatch(NUMBER, version): sys.exit(f"versi {version} tidak berbentuk 1.2.3")
rows = []
for f in sorted((dist / "apps" / "rimakata").iterdir()):
    if not re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9._-]{0,38}", f.name): sys.exit(f"nama {f.name} tidak akan diterima Rimakata")
    data = f.read_bytes(); rows.append(f"{hashlib.sha256(data).hexdigest()} {len(data)} {f.name}\n")
text, out = f"Rimakata {version}\n" + "".join(rows), dist / "terbaru"
pieces = news()
if not pieces or pieces[0][0] != version: print(f"{told.name} belum menyebut {version}")
for v, piece in pieces: # whole ones only
    if len((text + piece).encode("utf-8")) > MOST:
        if v == version: sys.exit(f"yang baru di {version} terlalu panjang: daftarnya {len((text + piece).encode('utf-8'))} byte, paling banyak {MOST}")
        break
    text += piece
old = out.read_text("utf-8") if out.exists() else ""
if old.startswith(text + MARK) and genuine(text, base64.b64decode(old[len(text) + len(MARK):])): sys.exit()
if not private.exists():
    print(f"dist/terbaru TIDAK diperbarui: kunci {private} tidak ada. Jangan unggah dist tanpa daftar yang cocok."); sys.exit()
signature = subprocess.run(["openssl", "dgst", "-sha256", "-sign", str(private)], input=text.encode("utf-8"), capture_output=True, check=True).stdout
if not genuine(text, signature): sys.exit(f"{private} bukan pasangan {public}")
with open(out, "w", encoding="utf-8", newline="\n") as f: f.write(text + MARK + base64.b64encode(signature).decode() + "\n")
print(f"dist/terbaru: Rimakata {version}, {len(rows)} file, ditandatangani")
