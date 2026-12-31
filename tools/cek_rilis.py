"""Periksa rilis seperti Disc memeriksanya, sebelum dan sesudah diunggah.
cek_rilis.py             isi commit terakhir, yaitu yang akan diunggah
cek_rilis.py github      yang sedang dilayani GitHub (setelah diunggah, daftar lama bisa bertahan sampai 5 menit)
cek_rilis.py <alamat> [zip di Releases]    folder dist di alamat lain

Rilis yang lolos: daftarnya bertanda tangan sah, tiap file sama dengan yang di daftar, dan versinya cocok di mana-mana.
Yang tidak lolos jangan diunggah: setiap Disc akan menolaknya, atau tidak pernah menawarkannya."""
import base64, hashlib, io, pathlib, re, subprocess, sys, tempfile, urllib.error, urllib.request, zipfile
GITHUB = "https://raw.githubusercontent.com/devarify/rimakata/main/dist"
RELEASES = "https://github.com/devarify/rimakata/releases/latest/download/rimakata.zip"
wrong = []
def committed(path, where="HEAD"):
    r = subprocess.run(["git", "show", f"{where}:{path}"], capture_output=True)
    return r.stdout if r.returncode == 0 else None
def fetched(url):
    try:
        with urllib.request.urlopen(url, timeout=20) as r: return r.read()
    except (urllib.error.URLError, OSError): return None
def served(path): return fetched(f"{base}/{path[len('dist/'):]}")
def split(text): # what is signed, and the signature
    signed, mark, code = (text or b"").rpartition(b"\ntanda ")
    return (signed + b"\n", code) if mark else (b"", b"")
def genuine(signed, code, key):
    with tempfile.TemporaryDirectory() as d:
        d = pathlib.Path(d); (d / "kunci").write_bytes(key or b"")
        try: (d / "tanda").write_bytes(base64.b64decode(code.strip(), validate=True))
        except ValueError: return False
        return subprocess.run(["openssl", "dgst", "-sha256", "-verify", str(d / "kunci"), "-signature", str(d / "tanda")], input=signed, capture_output=True).returncode == 0
def version_of(signed):
    m = re.match(rb"Rimakata (\d+\.\d+\.\d+)\n", signed); return m[1].decode() if m else "?"
def number(v): return tuple(int(n) for n in v.split(".")) if v != "?" else ()

where = sys.argv[1] if len(sys.argv) > 1 else ""
base = GITHUB if where == "github" else where.rstrip("/")
released = RELEASES if where == "github" else sys.argv[2] if len(sys.argv) > 2 else ""
take = served if where else committed
listed = take("dist/terbaru")
if listed is None: sys.exit("GAGAL: dist/terbaru tidak ada" + (" di sana" if where else " di commit terakhir"))
signed, code = split(listed)
if not genuine(signed, code, committed("assets/pembaruan.pub")): sys.exit("GAGAL: tanda tangan dist/terbaru tidak sah")
version = version_of(signed)
made = re.search(rb"^VERSION := (\S+)", committed("Makefile") or b"", re.M)
if not made or made[1].decode() != version: wrong.append(f"Makefile menyebut versi {made[1].decode() if made else '?'}, daftarnya {version}")
files = {name: (digest, int(size)) for digest, size, name in (row.split(" ") for row in signed.decode("utf-8").splitlines()[1:] if not row.startswith("#"))}
content = {name: take(f"dist/apps/rimakata/{name}") for name in files}
for name, (digest, size) in files.items():
    data = content[name]
    if data is None: wrong.append(f"{name} ada di daftar, tetapi filenya tidak ada")
    elif len(data) != size or hashlib.sha256(data).hexdigest() != digest: wrong.append(f"{name} bukan yang ditandatangani")
if f"\n#+{version}\n#+".encode() not in signed: wrong.append(f"daftarnya tidak menyebut apa yang baru di {version}; tulis di assets/yang-baru.txt")
if len(listed) > 4096: wrong.append(f"daftarnya {len(listed)} byte, terlalu panjang: versi lama membaca paling banyak 4096")
if f"Rimakata {version}".encode() not in (content.get("rimakata") or b""): wrong.append(f"program rimakata tidak menyebut versi {version}")
try:
    with zipfile.ZipFile(io.BytesIO(take("dist/rimakata.zip") or b"")) as z: packed = {n.removeprefix("apps/rimakata/"): z.read(n) for n in z.namelist()}
except zipfile.BadZipFile: packed = {}
if packed != content: wrong.append("isi rimakata.zip berbeda dari foldernya")
if released and fetched(released) != take("dist/rimakata.zip"): wrong.append(f"yang di Releases bukan rimakata.zip versi {version}; lihat tab Actions di GitHub, itu yang menaruhnya di sana")
if not where:
    there = subprocess.run(["git", "ls-tree", "-r", "--name-only", "HEAD", "dist/apps/rimakata"], capture_output=True, text=True).stdout.split("\n")
    for path in filter(None, there):
        if path.split("/")[-1] not in files: wrong.append(f"{path} tidak ada di daftar")
    before = split(committed("dist/terbaru", "origin/main"))[0]
    if before and before != signed and not number(version) > number(version_of(before)): wrong.append(f"versi {version_of(before)} sudah terbit dengan isi lain; naikkan VERSION di Makefile")
for w in wrong: print("GAGAL:", w)
if wrong: sys.exit(1)
print(f"Rimakata {version}: {len(files)} file cocok dengan daftarnya, dan tanda tangannya sah" + (". Yang di Releases sama" if released else ""))
